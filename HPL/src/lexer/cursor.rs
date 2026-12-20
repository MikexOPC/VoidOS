use crate::diagnostics::Position;

pub(super) struct Cursor<'source> {
    pub source: &'source str,
    pub position: Position,
}

impl<'source> Cursor<'source> {
    // ====== new ====== //
    pub fn new(source: &'source str) -> Self {
        Self {
            source,
            position: Position::default(),
        }
    }

    // ====== read_remaining ====== //
    pub fn read_remaining(&self) -> &'source str {
        &self.source[self.position.byte_offset..]
    }

    // ====== peek_character ====== //
    pub fn peek_character(&self) -> Option<char> {
        self.read_remaining().chars().next()
    }

    // ====== advance_character ====== //
    pub fn advance_character(&mut self) {
        let Some(character) = self.peek_character() else {
            return;
        };
        self.position.byte_offset += character.len_utf8();
        if character == '\r' && self.read_remaining().starts_with('\n') {
            self.position.byte_offset += 1;
        }
        if matches!(character, '\r' | '\n') {
            self.position.line_number += 1;
            self.position.column_number = 1;
            return;
        }
        self.position.column_number += 1;
    }
}
