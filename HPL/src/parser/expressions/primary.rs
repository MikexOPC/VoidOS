use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::diagnostics::{Diagnostic, ParserError, Span};
use crate::lexer::TokenKind;
use crate::parser::state::Parser;

impl Parser<'_> {
    // ====== parse_primary ====== //
    pub fn parse_primary(&mut self) -> Result<ExpressionId, Diagnostic> {
        let Some(token) = self.tokens.get(self.token_index) else {
            return Err(self.create_error(ParserError::Expression));
        };
        let text = token.read_text(self.source).to_owned();
        let span = token.span;
        let kind = match token.kind {
            TokenKind::Integer => ExpressionKind::Integer(text),
            TokenKind::Float => ExpressionKind::Float(text),
            TokenKind::Char => ExpressionKind::Char(text),
            TokenKind::RawString => ExpressionKind::RawString(text),
            TokenKind::Keyword if matches!(text.as_str(), "true" | "false") => {
                ExpressionKind::Boolean(text == "true")
            }
            TokenKind::Identifier => return self.parse_name_expression(text, span),
            TokenKind::Keyword if matches!(text.as_str(), "int" | "bool") => {
                return self.parse_conversion_call(text, span);
            }
            TokenKind::Symbol if text == "[" => {
                return self.parse_array_literal(span);
            }
            _ => return Err(self.create_error(ParserError::Expression)),
        };
        self.token_index += 1;
        self.add_expression(kind, span)
    }

    // ====== parse_name_expression ====== //
    fn parse_name_expression(
        &mut self,
        name: String,
        span: Span,
    ) -> Result<ExpressionId, Diagnostic> {
        self.token_index += 1;
        if self.consume_text("(") {
            return self.parse_call_arguments(name, span);
        }
        let mut expression = self.add_expression(ExpressionKind::Name(name), span)?;
        loop {
            if self.consume_text(".") {
                let field = self.read_identifier()?;
                let kind = ExpressionKind::FieldAccess {
                    object: expression,
                    field,
                };
                expression = self.add_expression(kind, self.span_from(span.start))?;
            } else if self.consume_text("[") {
                let index = self.parse_nested(Self::parse_expression)?;
                self.expect_text("]", ParserError::ClosingBracket)?;
                let kind = ExpressionKind::IndexAccess {
                    array: expression,
                    index,
                };
                expression = self.add_expression(kind, self.span_from(span.start))?;
            } else {
                break;
            }
        }
        Ok(expression)
    }

    // ====== parse_array_literal ====== //
    fn parse_array_literal(&mut self, span: Span) -> Result<ExpressionId, Diagnostic> {
        self.token_index += 1;
        let first = self.parse_nested(Self::parse_expression)?;
        if self.consume_text(";") {
            let count = self.read_array_length_literal()?;
            self.expect_text("]", ParserError::ClosingBracket)?;
            let kind = ExpressionKind::ArrayRepeat {
                value: first,
                count,
            };
            return self.add_expression(kind, self.span_from(span.start));
        }
        let mut elements = vec![first];
        while self.consume_text(",") {
            elements.push(self.parse_nested(Self::parse_expression)?);
        }
        self.expect_text("]", ParserError::ClosingBracket)?;
        self.add_expression(
            ExpressionKind::ArrayLiteral(elements),
            self.span_from(span.start),
        )
    }

    // ====== parse_conversion_call ====== //
    fn parse_conversion_call(
        &mut self,
        name: String,
        span: Span,
    ) -> Result<ExpressionId, Diagnostic> {
        self.token_index += 1;
        self.expect_text("(", ParserError::OpeningParenthesis)?;
        self.parse_call_arguments(name, span)
    }

    // ====== parse_call_arguments ====== //
    fn parse_call_arguments(
        &mut self,
        name: String,
        span: Span,
    ) -> Result<ExpressionId, Diagnostic> {
        let mut arguments = Vec::new();
        if !self.consume_text(")") {
            loop {
                arguments.push(self.parse_call_argument()?);
                if !self.consume_text(",") {
                    break;
                }
            }
            self.expect_text(")", ParserError::ClosingParenthesis)?;
        }
        self.add_expression(
            ExpressionKind::Call { name, arguments },
            self.span_from(span.start),
        )
    }

    // ====== parse_call_argument ====== //
    fn parse_call_argument(&mut self) -> Result<ExpressionId, Diagnostic> {
        let start = self.read_current_span().start;
        if !self.consume_text("&") {
            return self.parse_expression();
        }
        if self.consume_text("let") {
            let name = self
                .read_identifier()
                .map_err(|_| self.create_error(ParserError::MutableAccess))?;
            let fields = self.read_field_path()?;
            let kind = match fields.is_empty() {
                true => ExpressionKind::MutableAccess(name),
                false => ExpressionKind::MutableFieldAccess { name, fields },
            };
            return self.add_expression(kind, self.span_from(start));
        }
        let name = self
            .read_identifier()
            .map_err(|_| self.create_error(ParserError::Reference))?;
        let fields = self.read_field_path()?;
        let kind = match fields.is_empty() {
            true => ExpressionKind::SharedAccess(name),
            false => ExpressionKind::SharedFieldAccess { name, fields },
        };
        self.add_expression(kind, self.span_from(start))
    }
}

impl Parser<'_> {
    // ====== read_field_path ====== //
    pub fn read_field_path(&mut self) -> Result<Vec<String>, Diagnostic> {
        let mut fields = Vec::new();
        while self.consume_text(".") {
            fields.push(self.read_identifier()?);
        }
        Ok(fields)
    }
}
