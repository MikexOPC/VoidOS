use super::state::Parser;
use crate::diagnostics::{Diagnostic, ErrorKind, ParserError, Position, Span};
use crate::lexer::TokenKind;

impl Parser<'_> {
    // ====== read_current_text ====== //
    pub fn read_current_text(&self) -> &str {
        self.tokens
            .get(self.token_index)
            .map_or("", |token| token.read_text(self.source))
    }

    // ====== read_current_span ====== //
    pub fn read_current_span(&self) -> Span {
        self.tokens
            .get(self.token_index)
            .map_or_else(|| Span::point(self.read_end_position()), |token| token.span)
    }

    // ====== read_end_position ====== //
    fn read_end_position(&self) -> Position {
        self.end_position
    }

    // ====== span_from ====== //
    pub fn span_from(&self, start: Position) -> Span {
        let end = self
            .token_index
            .checked_sub(1)
            .and_then(|index| self.tokens.get(index))
            .map_or(start, |token| token.span.end);
        Span { start, end }
    }

    // ====== consume_text ====== //
    pub fn consume_text(&mut self, expected: &str) -> bool {
        if self.read_current_text() != expected {
            return false;
        }
        self.token_index += 1;
        true
    }

    // ====== expect_text ====== //
    pub fn expect_text(&mut self, expected: &str, error: ParserError) -> Result<(), Diagnostic> {
        if self.consume_text(expected) {
            return Ok(());
        }
        Err(self.create_error(error))
    }

    // ====== create_error ====== //
    pub fn create_error(&self, error: ParserError) -> Diagnostic {
        Diagnostic::new(ErrorKind::Parser(error), self.read_current_span())
    }

    // ====== read_identifier ====== //
    pub fn read_identifier(&mut self) -> Result<String, Diagnostic> {
        if self
            .tokens
            .get(self.token_index)
            .is_none_or(|token| token.kind != TokenKind::Identifier)
        {
            return Err(self.create_error(ParserError::Identifier));
        }
        let name = self.read_current_text().to_owned();
        self.token_index += 1;
        Ok(name)
    }

    // ====== read_type_name ====== //
    pub fn read_type_name(&mut self) -> Result<String, Diagnostic> {
        self.read_type_name_depth(0)
    }

    // ====== read_type_name_depth ====== //
    fn read_type_name_depth(&mut self, depth: usize) -> Result<String, Diagnostic> {
        if depth > 8 {
            return Err(self.create_error(ParserError::TypeName));
        }
        if self.read_current_text() == "list"
            && self
                .tokens
                .get(self.token_index + 1)
                .is_some_and(|token| token.read_text(self.source) == "<")
        {
            self.token_index += 2;
            let element = self.read_type_name_depth(depth + 1)?;
            let suffix = self.read_array_type_suffix()?;
            self.expect_text(">", ParserError::TypeName)?;
            return Ok(format!("list<{element}{suffix}>"));
        }
        if matches!(self.read_current_text(), "int" | "bool") {
            let name = self.read_current_text().to_owned();
            self.token_index += 1;
            return Ok(name);
        }
        self.read_identifier()
            .map_err(|_| self.create_error(ParserError::TypeName))
    }

    // ====== read_array_length_literal ====== //
    pub fn read_array_length_literal(&mut self) -> Result<String, Diagnostic> {
        if self
            .tokens
            .get(self.token_index)
            .is_none_or(|token| token.kind != TokenKind::Integer)
        {
            return Err(self.create_error(ParserError::ArrayLength));
        }
        let length = self.read_current_text().to_owned();
        self.token_index += 1;
        Ok(length)
    }

    // ====== read_array_type_suffix ====== //
    pub fn read_array_type_suffix(&mut self) -> Result<String, Diagnostic> {
        let mut suffix = String::new();
        while self.consume_text("[") {
            let length = self.read_array_length_literal()?;
            self.expect_text("]", ParserError::ClosingBracket)?;
            suffix.push('[');
            suffix.push_str(&length);
            suffix.push(']');
        }
        Ok(suffix)
    }

    // ====== recover_statement ====== //
    pub fn recover_statement(&mut self, start_index: usize) {
        if self.token_index == start_index && self.read_current_text() != "}" {
            self.token_index += 1;
        }
        while self.token_index < self.tokens.len() {
            if self.consume_text(";") {
                return;
            }
            if matches!(
                self.read_current_text(),
                "}" | "int"
                    | "bool"
                    | "const"
                    | "let"
                    | "return"
                    | "if"
                    | "while"
                    | "for"
                    | "function"
            ) {
                return;
            }
            self.token_index += 1;
        }
    }
}
