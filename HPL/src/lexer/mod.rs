mod classification;
mod cursor;
mod token;
mod trivia;
mod validation;
use validation::validate_source;

use crate::diagnostics::{Diagnostic, ErrorKind, Span};
use crate::source_reader::SourceLimits;
use classification::{
    classify_identifier, is_identifier_part, is_identifier_start, read_symbol_length,
};
use cursor::Cursor;
pub use token::{Token, TokenKind};
use trivia::{scan_raw_string, skip_trivia};

#[derive(Debug, PartialEq, Eq)]
pub struct LexReport {
    pub tokens: Vec<Token>,
    pub diagnostics: Vec<Diagnostic>,
}

// ====== lex_source ====== //
pub fn lex_source(source: &str, limits: SourceLimits) -> LexReport {
    let mut report = LexReport {
        tokens: Vec::new(),
        diagnostics: Vec::new(),
    };
    if let Some(diagnostic) = validate_source(source, limits) {
        report.diagnostics.push(diagnostic);
        return report;
    }
    let mut cursor = Cursor::new(source);
    if cursor.peek_character() == Some('\u{feff}') {
        cursor.advance_character();
        cursor.position.column_number = 1;
    }
    while cursor.peek_character().is_some()
        && report.diagnostics.len() < limits.maximum_errors.max(1)
    {
        let start = cursor.position;
        let result = scan_next_token(&mut cursor);
        let span = Span {
            start,
            end: cursor.position,
        };
        if !record_scan_result(result, span, &mut report, limits) {
            break;
        }
    }
    report
}

// ====== record_scan_result ====== //
fn record_scan_result(
    result: Result<Option<TokenKind>, ErrorKind>,
    span: Span,
    report: &mut LexReport,
    limits: SourceLimits,
) -> bool {
    match result {
        Ok(Some(_)) if report.tokens.len() >= limits.maximum_tokens => {
            report
                .diagnostics
                .push(Diagnostic::new(ErrorKind::TokenLimit, span));
            return false;
        }
        Ok(Some(kind)) => report.tokens.push(Token { kind, span }),
        Ok(None) => {}
        Err(kind) => report.diagnostics.push(Diagnostic::new(kind, span)),
    }
    true
}

// ====== scan_next_token ====== //
fn scan_next_token(cursor: &mut Cursor<'_>) -> Result<Option<TokenKind>, ErrorKind> {
    if skip_trivia(cursor)? {
        return Ok(None);
    }
    let Some(character) = cursor.peek_character() else {
        return Ok(None);
    };
    if is_identifier_start(character) {
        return Ok(Some(scan_identifier(cursor)));
    }
    if character.is_ascii_digit() {
        return scan_number(cursor).map(Some);
    }
    if character == '"' {
        scan_raw_string(cursor)?;
        return Ok(Some(TokenKind::RawString));
    }
    if character == '\'' {
        scan_char_literal(cursor)?;
        return Ok(Some(TokenKind::Char));
    }
    if let Some(symbol_length) = read_symbol_length(cursor.read_remaining()) {
        for _ in 0..symbol_length {
            cursor.advance_character();
        }
        return Ok(Some(TokenKind::Symbol));
    }
    cursor.advance_character();
    Err(ErrorKind::UnknownCharacter)
}

// ====== scan_identifier ====== //
fn scan_identifier(cursor: &mut Cursor<'_>) -> TokenKind {
    let start_offset = cursor.position.byte_offset;
    while cursor.peek_character().is_some_and(is_identifier_part) {
        cursor.advance_character();
    }
    classify_identifier(&cursor.source[start_offset..cursor.position.byte_offset])
}

// ====== scan_number ====== //
fn scan_number(cursor: &mut Cursor<'_>) -> Result<TokenKind, ErrorKind> {
    let remaining = cursor.read_remaining();
    if remaining.starts_with("0x") || remaining.starts_with("0X") {
        cursor.advance_character();
        cursor.advance_character();
        let mut digits = 0usize;
        while cursor
            .peek_character()
            .is_some_and(|next| next.is_ascii_hexdigit())
        {
            cursor.advance_character();
            digits += 1;
        }
        return if digits > 0 {
            Ok(TokenKind::Integer)
        } else {
            Err(ErrorKind::UnknownCharacter)
        };
    }
    if remaining.starts_with("0b") || remaining.starts_with("0B") {
        cursor.advance_character();
        cursor.advance_character();
        let mut digits = 0usize;
        while cursor
            .peek_character()
            .is_some_and(|next| matches!(next, '0' | '1'))
        {
            cursor.advance_character();
            digits += 1;
        }
        if digits == 0
            || cursor
                .peek_character()
                .is_some_and(|next| next.is_ascii_digit())
        {
            return Err(ErrorKind::UnknownCharacter);
        }
        return Ok(TokenKind::Integer);
    }
    while cursor
        .peek_character()
        .is_some_and(|next| next.is_ascii_digit())
    {
        cursor.advance_character();
    }
    let remaining = cursor.read_remaining();
    if remaining.starts_with('.') && remaining.as_bytes().get(1).is_some_and(u8::is_ascii_digit) {
        cursor.advance_character();
        while cursor
            .peek_character()
            .is_some_and(|next| next.is_ascii_digit())
        {
            cursor.advance_character();
        }
        return Ok(TokenKind::Float);
    }
    Ok(TokenKind::Integer)
}

// ====== scan_char_literal ====== //
fn scan_char_literal(cursor: &mut Cursor<'_>) -> Result<(), ErrorKind> {
    cursor.advance_character();
    match cursor.peek_character() {
        Some('\\') => {
            cursor.advance_character();
            match cursor.peek_character() {
                Some('\r' | '\n') | None => return Err(ErrorKind::UnclosedString),
                Some(_) => cursor.advance_character(),
            }
        }
        Some('\'' | '\r' | '\n') | None => return Err(ErrorKind::UnclosedString),
        Some(_) => cursor.advance_character(),
    }
    if cursor.peek_character() == Some('\'') {
        cursor.advance_character();
        return Ok(());
    }
    Err(ErrorKind::UnclosedString)
}
