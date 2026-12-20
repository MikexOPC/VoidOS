use crate::abstract_syntax_tree::{ExpressionId, StatementId, StatementKind, WhenArm, WhenPattern};
use crate::diagnostics::{Diagnostic, ParserError};
use crate::lexer::TokenKind;
use crate::parser::state::Parser;

impl Parser<'_> {
    // ====== parse_condition ====== //
    fn parse_condition(&mut self) -> Result<ExpressionId, Diagnostic> {
        self.expect_text("(", ParserError::OpeningParenthesis)?;
        let condition = self.parse_expression()?;
        self.expect_text(")", ParserError::ClosingParenthesis)?;
        Ok(condition)
    }

    // ====== parse_if ====== //
    pub fn parse_if(&mut self) -> Result<StatementId, Diagnostic> {
        self.parse_nested(|parser| parser.parse_if_body())
    }

    // ====== parse_if_body ====== //
    fn parse_if_body(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        let condition = self.parse_condition()?;
        let then_block = self.parse_block()?;
        let else_branch = self.parse_else_branch()?;
        self.add_statement(
            StatementKind::If {
                condition,
                then_block,
                else_branch,
            },
            start,
        )
    }

    // ====== parse_else_branch ====== //
    fn parse_else_branch(&mut self) -> Result<Option<StatementId>, Diagnostic> {
        if !self.consume_text("else") {
            return Ok(None);
        }
        if self.read_current_text() == "if" {
            return self.parse_if().map(Some);
        }
        self.parse_block().map(Some)
    }

    // ====== parse_while ====== //
    pub fn parse_while(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        let condition = self.parse_condition()?;
        let body = self.parse_block()?;
        self.add_statement(StatementKind::While { condition, body }, start)
    }

    // ====== parse_for ====== //
    pub fn parse_for(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        self.expect_text("(", ParserError::OpeningParenthesis)?;
        let initializer = self.parse_for_initializer()?;
        self.expect_text(";", ParserError::Semicolon)?;
        let condition = self.parse_expression()?;
        self.expect_text(";", ParserError::Semicolon)?;
        let update = self.parse_for_update()?;
        self.expect_text(")", ParserError::ClosingParenthesis)?;
        let body = self.parse_block()?;
        self.add_statement(
            StatementKind::For {
                initializer,
                condition,
                update,
                body,
            },
            start,
        )
    }

    // ====== parse_for_initializer ====== //
    fn parse_for_initializer(&mut self) -> Result<StatementId, Diagnostic> {
        if self.read_current_text() == "let" {
            return self.parse_assignment();
        }
        self.parse_variable()
    }

    // ====== parse_for_update ====== //
    fn parse_for_update(&mut self) -> Result<StatementId, Diagnostic> {
        if self.read_current_text() == "let" {
            return self.parse_assignment();
        }
        let start = self.read_current_span().start;
        let name = self.read_identifier()?;
        self.expect_text("++", ParserError::Statement)?;
        self.add_statement(StatementKind::Increment(name), start)
    }

    // ====== parse_when ====== //
    pub fn parse_when(&mut self) -> Result<StatementId, Diagnostic> {
        self.parse_nested(|parser| parser.parse_when_body())
    }

    // ====== parse_when_body ====== //
    fn parse_when_body(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        let target = self.parse_condition()?;
        self.expect_text("{", ParserError::OpeningBrace)?;
        let mut arms = Vec::new();
        while self.read_current_text() != "}" && self.token_index < self.tokens.len() {
            arms.push(self.parse_when_arm()?);
            self.ensure_node_budget()?;
        }
        if arms.is_empty() {
            return Err(self.create_error(ParserError::Statement));
        }
        self.expect_text("}", ParserError::ClosingBrace)?;
        self.add_statement(StatementKind::When { target, arms }, start)
    }

    // ====== parse_when_arm ====== //
    fn parse_when_arm(&mut self) -> Result<WhenArm, Diagnostic> {
        let start = self.read_current_span().start;
        let pattern = self.parse_when_pattern()?;
        self.expect_text("->", ParserError::Statement)?;
        let body = self.parse_block()?;
        Ok(WhenArm {
            pattern,
            body,
            span: self.span_from(start),
        })
    }

    // ====== parse_when_pattern ====== //
    fn parse_when_pattern(&mut self) -> Result<WhenPattern, Diagnostic> {
        if self.consume_text("_") {
            return Ok(WhenPattern::Wildcard);
        }
        if self.consume_text("-") {
            let text = self.read_integer_token()?;
            return Ok(WhenPattern::NegativeInteger(text));
        }
        if self
            .tokens
            .get(self.token_index)
            .is_some_and(|token| token.kind == TokenKind::Integer)
        {
            let text = self.read_integer_token()?;
            return Ok(WhenPattern::Integer(text));
        }
        let enum_name = self.read_identifier()?;
        self.expect_text(".", ParserError::Statement)?;
        let variant = self.read_identifier()?;
        Ok(WhenPattern::Variant { enum_name, variant })
    }

    // ====== read_integer_token ====== //
    fn read_integer_token(&mut self) -> Result<String, Diagnostic> {
        let Some(token) = self.tokens.get(self.token_index) else {
            return Err(self.create_error(ParserError::Expression));
        };
        if token.kind != TokenKind::Integer {
            return Err(self.create_error(ParserError::Expression));
        }
        let text = token.read_text(self.source).to_owned();
        self.token_index += 1;
        Ok(text)
    }
}
