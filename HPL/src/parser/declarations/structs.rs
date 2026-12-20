use crate::abstract_syntax_tree::{EnumDeclaration, EnumVariant, Field, StructDeclaration};
use crate::diagnostics::{Diagnostic, ParserError};
use crate::parser::state::Parser;

impl Parser<'_> {
    // ====== parse_struct ====== //
    pub fn parse_struct(&mut self) -> Result<(), Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        let name = self.read_identifier()?;
        self.expect_text("{", ParserError::OpeningBrace)?;
        let mut fields = Vec::new();
        while self.read_current_text() != "}" && self.token_index < self.tokens.len() {
            fields.push(self.parse_field()?);
            self.ensure_node_budget()?;
        }
        if fields.is_empty() {
            return Err(self.create_error(ParserError::EmptyStruct));
        }
        self.expect_text("}", ParserError::ClosingBrace)?;
        self.program.structs.push(StructDeclaration {
            is_public: false,
            name,
            fields,
            span: self.span_from(start),
        });
        Ok(())
    }

    // ====== parse_public_struct ====== //
    pub fn parse_public_struct(
        &mut self,
        start: crate::diagnostics::Position,
    ) -> Result<(), Diagnostic> {
        self.parse_struct()?;
        if let Some(declaration) = self.program.structs.last_mut() {
            declaration.is_public = true;
            declaration.span.start = start;
        }
        Ok(())
    }

    // ====== parse_field ====== //
    fn parse_field(&mut self) -> Result<Field, Diagnostic> {
        let start = self.read_current_span().start;
        let (name, declared_type) = self.read_binding()?;
        self.expect_text(";", ParserError::Semicolon)?;
        Ok(Field {
            name,
            declared_type,
            span: self.span_from(start),
        })
    }

    // ====== parse_enum ====== //
    pub fn parse_enum(&mut self) -> Result<(), Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        let name = self.read_identifier()?;
        self.expect_text("{", ParserError::OpeningBrace)?;
        let mut variants = Vec::new();
        while self.read_current_text() != "}" && self.token_index < self.tokens.len() {
            let v_start = self.read_current_span().start;
            let variant_name = self.read_identifier()?;
            variants.push(EnumVariant {
                name: variant_name,
                span: self.span_from(v_start),
            });
            self.ensure_node_budget()?;
            if !self.consume_text(",") {
                break;
            }
        }
        if variants.is_empty() {
            return Err(self.create_error(ParserError::EmptyStruct));
        }
        self.expect_text("}", ParserError::ClosingBrace)?;
        self.program.enums.push(EnumDeclaration {
            is_public: false,
            name,
            variants,
            span: self.span_from(start),
        });
        Ok(())
    }

    // ====== parse_public_enum ====== //
    pub fn parse_public_enum(
        &mut self,
        start: crate::diagnostics::Position,
    ) -> Result<(), Diagnostic> {
        self.parse_enum()?;
        if let Some(declaration) = self.program.enums.last_mut() {
            declaration.is_public = true;
            declaration.span.start = start;
        }
        Ok(())
    }
}
