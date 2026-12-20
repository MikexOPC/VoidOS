use super::TokenKind;

const KEYWORDS: &[&str] = &[
    "int", "bool", "const", "let", "function", "void", "if", "else", "while", "for", "break",
    "continue", "return", "true", "false", "public", "struct", "enum", "when",
];
const DOUBLE_SYMBOLS: &[&str] = &["++", "==", "!=", "<=", ">=", "&&", "||", "<<", ">>", "->"];
const SINGLE_SYMBOLS: &str = "+-*/%=<>()[]{};:,&#.!~|^";

// ====== is_identifier_start ====== //
pub(super) fn is_identifier_start(character: char) -> bool {
    character.is_ascii_alphabetic() || character == '_'
}

// ====== is_identifier_part ====== //
pub(super) fn is_identifier_part(character: char) -> bool {
    is_identifier_start(character) || character.is_ascii_digit()
}

// ====== classify_identifier ====== //
pub(super) fn classify_identifier(text: &str) -> TokenKind {
    if KEYWORDS.contains(&text) {
        TokenKind::Keyword
    } else {
        TokenKind::Identifier
    }
}

// ====== read_symbol_length ====== //
pub(super) fn read_symbol_length(remaining: &str) -> Option<usize> {
    if DOUBLE_SYMBOLS
        .iter()
        .any(|symbol| remaining.starts_with(symbol))
    {
        return Some(2);
    }
    remaining
        .chars()
        .next()
        .filter(|character| SINGLE_SYMBOLS.contains(*character))
        .map(|_| 1)
}
