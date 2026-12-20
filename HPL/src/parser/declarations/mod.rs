mod bindings;
mod functions;
mod imports;
mod structs;
use super::state::Parser;
use crate::diagnostics::{Diagnostic, ErrorKind, ParserError};

impl Parser<'_> {
    // ====== parse_program ====== //
    pub fn parse_program(&mut self) {
        while self.token_index < self.tokens.len()
            && self.diagnostics.len() < self.limits.maximum_errors
        {
            let start_index = self.token_index;
            if let Err(diagnostic) = self.parse_declaration() {
                let is_fatal = matches!(
                    diagnostic.kind,
                    ErrorKind::Parser(ParserError::DepthLimit | ParserError::NodeLimit)
                );
                if self.diagnostics.len() < self.limits.maximum_errors {
                    self.diagnostics.push(diagnostic);
                }
                if is_fatal {
                    break;
                }
                self.recover_declaration(start_index);
            }
        }
    }

    // ====== parse_declaration ====== //
    fn parse_declaration(&mut self) -> Result<(), Diagnostic> {
        if self.read_current_text() == "#" {
            return self.parse_import();
        }
        if self.read_current_text() == "public" {
            return self.parse_public_function();
        }
        if self.read_current_text() == "function" {
            return self.parse_function();
        }
        if self.read_current_text() == "struct" {
            return self.parse_struct();
        }
        if self.read_current_text() == "enum" {
            return self.parse_enum();
        }
        if self.is_main_start() {
            return self.parse_main();
        }
        if self.is_variable_start() {
            let statement = self.parse_variable()?;
            self.expect_text(";", ParserError::Semicolon)?;
            let start = self.program.statements[statement].span.start;
            self.program.statements[statement].span = self.span_from(start);
            self.program.global_variables.push(statement);
            return Ok(());
        }
        Err(self.create_error(ParserError::Declaration))
    }

    // ====== is_main_start ====== //
    pub fn is_main_start(&self) -> bool {
        self.read_current_text() == "int"
            && self
                .tokens
                .get(self.token_index + 1)
                .is_some_and(|token| token.read_text(self.source) == "main")
            && self
                .tokens
                .get(self.token_index + 2)
                .is_some_and(|token| token.read_text(self.source) == "(")
    }

    // ====== recover_declaration ====== //
    fn recover_declaration(&mut self, start_index: usize) {
        if self.token_index == start_index {
            self.token_index += 1;
        }
        while self.token_index < self.tokens.len() {
            if matches!(
                self.read_current_text(),
                "function" | "struct" | "enum" | "public" | "#"
            ) || self.is_variable_start()
            {
                return;
            }
            self.token_index += 1;
        }
    }
}
