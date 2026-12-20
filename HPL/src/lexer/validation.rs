use super::cursor::Cursor;
use crate::diagnostics::{Diagnostic, ErrorKind, Position, Span};
use crate::source_reader::SourceLimits;

// ====== validate_source ====== //
pub(super) fn validate_source(source: &str, limits: SourceLimits) -> Option<Diagnostic> {
    if source.len() > limits.maximum_bytes {
        return Some(Diagnostic::new(
            ErrorKind::SourceLimit,
            Span::point(Position::default()),
        ));
    }
    let mut cursor = Cursor::new(source);
    let mut line_start = 0;
    while let Some(character) = cursor.peek_character() {
        let position = cursor.position;
        if character == '\0' {
            return Some(Diagnostic::new(
                ErrorKind::NullCharacter,
                Span::point(position),
            ));
        }
        if !matches!(character, '\r' | '\n')
            && position.byte_offset - line_start + character.len_utf8() > limits.maximum_line_bytes
        {
            return Some(Diagnostic::new(ErrorKind::LineLimit, Span::point(position)));
        }
        cursor.advance_character();
        if matches!(character, '\r' | '\n') {
            line_start = cursor.position.byte_offset;
        }
    }
    None
}
