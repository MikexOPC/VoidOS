mod precedence;
mod primary;
use super::state::Parser;
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::diagnostics::{Diagnostic, ParserError, Span};
use precedence::read_precedence;

const MINIMUM_PRECEDENCE: u8 = 1;

impl Parser<'_> {
    // ====== parse_expression ====== //
    pub fn parse_expression(&mut self) -> Result<ExpressionId, Diagnostic> {
        self.parse_nested(|parser| parser.parse_binary(MINIMUM_PRECEDENCE))
    }

    // ====== parse_binary ====== //
    fn parse_binary(&mut self, minimum: u8) -> Result<ExpressionId, Diagnostic> {
        let mut left = self.parse_prefix()?;
        while let Some(precedence) = read_precedence(self.read_current_text()) {
            if precedence < minimum {
                break;
            }
            let operator = self.read_current_text().to_owned();
            self.token_index += 1;
            let right = self.parse_binary(precedence + 1)?;
            let span = Span {
                start: self.program.expressions[left].span.start,
                end: self.program.expressions[right].span.end,
            };
            left = self.add_expression(
                ExpressionKind::Binary {
                    operator,
                    left,
                    right,
                },
                span,
            )?;
        }
        Ok(left)
    }

    // ====== parse_prefix ====== //
    fn parse_prefix(&mut self) -> Result<ExpressionId, Diagnostic> {
        let start = self.read_current_span().start;
        if self.consume_text("-") {
            let operand = self.parse_nested(|parser| parser.parse_prefix())?;
            return self.add_expression(ExpressionKind::Negate(operand), self.span_from(start));
        }
        if self.consume_text("!") {
            let operand = self.parse_nested(|parser| parser.parse_prefix())?;
            return self.add_expression(ExpressionKind::LogicalNot(operand), self.span_from(start));
        }
        if self.consume_text("~") {
            let operand = self.parse_nested(|parser| parser.parse_prefix())?;
            return self.add_expression(ExpressionKind::BitwiseNot(operand), self.span_from(start));
        }
        if self.consume_text("(") {
            let expression = self.parse_expression()?;
            self.expect_text(")", ParserError::ClosingParenthesis)?;
            return Ok(expression);
        }
        self.parse_primary()
    }
}
