use super::parsing::{ComponentSource, Components, component_error};
use crate::diagnostics::Diagnostic;
use crate::source_reader::SourceLimits;

// ====== expand_pass ====== //
pub(super) fn expand_pass(
    source: &str,
    registry: &Components,
    limits: SourceLimits,
) -> Result<String, Diagnostic> {
    let document = ComponentSource::read(source, limits)?;
    let mut output = String::new();
    let mut cursor = 0;
    let mut index = 0;
    while index + 2 < document.tokens.len() {
        if let Some(body) = registry
            .get(document.word(index))
            .filter(|_| document.word(index + 2) == "{")
        {
            output.push_str(&source[cursor..document.tokens[index].span.start.byte_offset]);
            let closing = append_instance(&document, index, body, &mut output)?;
            cursor = document.tokens[closing].span.end.byte_offset;
            index = closing;
        }
        index += 1;
        if output.len() > limits.maximum_bytes {
            return Err(component_error());
        }
    }
    output.push_str(&source[cursor..]);
    Ok(output)
}

// ====== append_instance ====== //
fn append_instance(
    document: &ComponentSource<'_>,
    index: usize,
    body: &str,
    output: &mut String,
) -> Result<usize, Diagnostic> {
    let closing = document.close_block(index + 2)?;
    output.push_str(&format!(
        "Container {} {{\n{body}",
        document.word(index + 1)
    ));
    let start = document.tokens[index + 2].span.end.byte_offset;
    let end = document.tokens[closing].span.start.byte_offset;
    output.push_str(&document.text[start..end]);
    output.push_str("\n}");
    Ok(closing)
}

// ====== validate_expanded_depth ====== //
pub(super) fn validate_expanded_depth(
    source: &str,
    limits: SourceLimits,
) -> Result<(), Diagnostic> {
    let document = ComponentSource::read(source, limits)?;
    let mut nesting = 0usize;
    for token in &document.tokens {
        match token.read_text(source) {
            "{" => nesting += 1,
            "}" => nesting = nesting.saturating_sub(1),
            _ => {}
        }
        if nesting > super::parsing::MAXIMUM_COMPONENT_DEPTH {
            return Err(Diagnostic::new(
                crate::diagnostics::ErrorKind::UiComponent,
                token.span,
            ));
        }
    }
    Ok(())
}
