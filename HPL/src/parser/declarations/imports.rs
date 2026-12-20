use crate::abstract_syntax_tree::Import;
use crate::diagnostics::{Diagnostic, ErrorKind, ModuleError, ParserError};
use crate::lexer::TokenKind;
use crate::parser::state::Parser;

impl Parser<'_> {
    // ====== parse_import ====== //
    pub fn parse_import(&mut self) -> Result<(), Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        if !self.consume_text("use")
            || self
                .tokens
                .get(self.token_index)
                .is_none_or(|token| token.kind != TokenKind::RawString)
        {
            return Err(self.create_module_error(ModuleError::Directive));
        }
        let raw_path = self.read_current_text();
        let path = raw_path[1..raw_path.len() - 1].to_owned();
        self.token_index += 1;
        self.expect_text(";", ParserError::Semicolon)?;
        if !self.program.functions.is_empty() || !self.program.global_variables.is_empty() {
            return Err(Diagnostic::new(
                ErrorKind::Module(ModuleError::ImportOrder),
                self.span_from(start),
            ));
        }
        self.ensure_node_budget()?;
        self.program.imports.push(Import {
            path,
            span: self.span_from(start),
        });
        Ok(())
    }

    // ====== parse_public_function ====== //
    pub fn parse_public_function(&mut self) -> Result<(), Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        if self.read_current_text() == "struct" {
            return self.parse_public_struct(start);
        }
        if self.read_current_text() == "enum" {
            return self.parse_public_enum(start);
        }
        if self.read_current_text() != "function" {
            return Err(Diagnostic::new(
                ErrorKind::Module(ModuleError::PublicDeclaration),
                self.span_from(start),
            ));
        }
        self.parse_function()?;
        if let Some(function) = self.program.functions.last_mut() {
            function.is_public = true;
            function.span.start = start;
        }
        Ok(())
    }

    // ====== create_module_error ====== //
    fn create_module_error(&self, error: ModuleError) -> Diagnostic {
        Diagnostic::new(ErrorKind::Module(error), self.read_current_span())
    }
}
