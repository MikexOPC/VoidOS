use crate::diagnostics::Span;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TokenKind {
    Keyword,
    Identifier,
    Integer,
    Float,
    Char,
    RawString,
    Symbol,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Token {
    pub kind: TokenKind,
    pub span: Span,
}

impl Token {
    // ====== read_text ====== //
    pub fn read_text<'source>(&self, source: &'source str) -> &'source str {
        source
            .get(self.span.start.byte_offset..self.span.end.byte_offset)
            .unwrap_or("")
    }
}
