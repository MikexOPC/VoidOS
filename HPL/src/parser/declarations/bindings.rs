use crate::abstract_syntax_tree::{StatementId, StatementKind, VariableDeclaration};
use crate::diagnostics::{Diagnostic, ParserError};
use crate::integer_kind::DEFAULT_INTEGER_KIND;
use crate::lexer::TokenKind;
use crate::parser::state::Parser;

const DECLARATION_TYPES: &[&str] = &["int", "bool", "string", "char", "float", "double", "buffer"];

impl Parser<'_> {
    // ====== is_list_type_start ====== //
    fn is_list_type_start(&self) -> bool {
        self.read_current_text() == "list"
            && self
                .tokens
                .get(self.token_index + 1)
                .is_some_and(|token| token.read_text(self.source) == "<")
    }

    // ====== is_variable_start ====== //
    pub fn is_variable_start(&self) -> bool {
        self.read_current_text() == "const"
            || self.is_list_type_start()
            || (DECLARATION_TYPES.contains(&self.read_current_text())
                && self
                    .tokens
                    .get(self.token_index + 1)
                    .is_none_or(|token| token.read_text(self.source) != "("))
            || self.is_user_type_start()
    }

    // ====== read_binding ====== //
    pub fn read_binding(&mut self) -> Result<(String, String), Diagnostic> {
        if self.is_list_type_start() {
            let base_type = self.read_type_name()?;
            let name = self.read_identifier()?;
            let array_suffix = self.read_array_type_suffix()?;
            let declared_type = format!("{base_type}{array_suffix}");
            return Ok((name, declared_type));
        }
        let base_type = self.read_current_text().to_owned();
        if !DECLARATION_TYPES.contains(&base_type.as_str()) && !self.is_user_type_start() {
            return Err(self.create_error(ParserError::TypeName));
        }
        self.token_index += 1;
        let name = self.read_identifier()?;
        let array_suffix = self.read_array_type_suffix()?;
        let element_type = if base_type == "int" {
            if self.consume_text(":") {
                self.read_type_name()?
            } else {
                DEFAULT_INTEGER_KIND.read_name().to_owned()
            }
        } else {
            base_type
        };
        let declared_type = format!("{element_type}{array_suffix}");
        Ok((name, declared_type))
    }

    // ====== parse_variable ====== //
    pub fn parse_variable(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        let is_constant = self.consume_text("const");
        let (name, declared_type) = self.read_binding()?;
        self.expect_text("=", ParserError::Assignment)?;
        let initializer = self.parse_expression()?;
        let declaration = VariableDeclaration {
            name,
            declared_type,
            is_constant,
            initializer,
        };
        self.add_statement(StatementKind::Variable(declaration), start)
    }
}

impl Parser<'_> {
    // ====== is_user_type_start ====== //
    pub fn is_user_type_start(&self) -> bool {
        self.is_identifier_at(self.token_index) && self.is_identifier_at(self.token_index + 1)
    }

    // ====== is_identifier_at ====== //
    fn is_identifier_at(&self, index: usize) -> bool {
        self.tokens
            .get(index)
            .is_some_and(|token| token.kind == TokenKind::Identifier)
    }
}
