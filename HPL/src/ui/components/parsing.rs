use crate::diagnostics::{Diagnostic, ErrorKind, Position, Span};
use crate::lexer::{Token, lex_source};
use crate::source_reader::SourceLimits;
use std::collections::BTreeMap;

pub(super) type Components = BTreeMap<String, String>;

pub(super) struct ComponentSource<'source> {
    pub text: &'source str,
    pub tokens: Vec<Token>,
}

impl<'source> ComponentSource<'source> {
    // ====== read ====== //
    pub fn read(text: &'source str, limits: SourceLimits) -> Result<Self, Diagnostic> {
        let report = lex_source(text, limits);
        if let Some(error) = report.diagnostics.into_iter().next() {
            return Err(error);
        }
        Ok(Self {
            text,
            tokens: report.tokens,
        })
    }

    // ====== word ====== //
    pub fn word(&self, index: usize) -> &str {
        self.tokens
            .get(index)
            .map(|token| token.read_text(self.text))
            .unwrap_or("")
    }

    // ====== close_block ====== //
    pub fn close_block(&self, opening: usize) -> Result<usize, Diagnostic> {
        let mut nesting = 0usize;
        for index in opening..self.tokens.len() {
            match self.word(index) {
                "{" => nesting += 1,
                "}" => nesting = nesting.checked_sub(1).ok_or_else(component_error)?,
                _ => {}
            }
            if nesting == 0 {
                return Ok(index);
            }
            if nesting > MAXIMUM_COMPONENT_DEPTH {
                return Err(component_error());
            }
        }
        Err(component_error())
    }
}

pub(super) const MAXIMUM_COMPONENT_DEPTH: usize = 64;

// ====== component_error ====== //
pub(super) fn component_error() -> Diagnostic {
    Diagnostic::new(ErrorKind::UiComponent, Span::point(Position::default()))
}

// ====== extract_definition ====== //
fn extract_definition(
    document: &ComponentSource<'_>,
    index: usize,
    registry: &mut Components,
) -> Result<usize, Diagnostic> {
    let diagnostic = || Diagnostic::new(ErrorKind::UiComponent, document.tokens[index].span);
    if index == 0 || document.word(index - 1) != "public" || document.word(index + 2) != "{" {
        return Err(diagnostic());
    }
    let name = document.word(index + 1);
    if document.tokens[index + 1].kind != crate::lexer::TokenKind::Identifier
        || registry.len() >= MAXIMUM_COMPONENT_DEPTH
    {
        return Err(diagnostic());
    }
    if matches!(
        name,
        "Container" | "Rectangle" | "Button" | "Text" | "Image"
    ) || registry.contains_key(name)
    {
        return Err(diagnostic());
    }
    let closing = document.close_block(index + 2)?;
    let start = document.tokens[index + 2].span.end.byte_offset;
    let end = document.tokens[closing].span.start.byte_offset;
    registry.insert(name.to_owned(), document.text[start..end].to_owned());
    Ok(closing)
}

// ====== extract_definitions ====== //
pub(super) fn extract_definitions(
    source: &str,
    registry: &mut Components,
    limits: SourceLimits,
) -> Result<String, Diagnostic> {
    let document = ComponentSource::read(source, limits)?;
    let mut output = String::new();
    let mut cursor = 0;
    let mut index = 0;
    let mut nesting = 0usize;
    while index < document.tokens.len() {
        nesting = update_nesting(nesting, document.word(index));
        if is_definition(&document, index, nesting) {
            let closing = extract_definition(&document, index, registry)?;
            let start = document.tokens[index - 1].span.start.byte_offset;
            output.push_str(&source[cursor..start]);
            output.push('\n');
            cursor = document.tokens[closing].span.end.byte_offset;
            index = closing;
        }
        index += 1;
    }
    output.push_str(&source[cursor..]);
    Ok(output)
}

// ====== update_nesting ====== //
fn update_nesting(nesting: usize, word: &str) -> usize {
    match word {
        "{" => nesting + 1,
        "}" => nesting.saturating_sub(1),
        _ => nesting,
    }
}

// ====== is_definition ====== //
fn is_definition(document: &ComponentSource<'_>, index: usize, nesting: usize) -> bool {
    nesting == 0
        && document.word(index) == "component"
        && (document.word(index + 2) == "{" || index > 0 && document.word(index - 1) == "public")
}
