use crate::abstract_syntax_tree::{AssignStep, ExpressionKind, StatementId, StatementKind};
use crate::diagnostics::{Diagnostic, ParserError};
use crate::parser::state::Parser;

impl Parser<'_> {
    // ====== parse_assignment ====== //
    pub fn parse_assignment(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        let name = self.read_identifier()?;
        let steps = self.read_assign_steps()?;
        self.expect_text("=", ParserError::Assignment)?;
        let value = self.parse_expression()?;
        let kind = build_assignment_kind(name, steps, value);
        self.add_statement(kind, start)
    }

    // ====== read_assign_steps ====== //
    fn read_assign_steps(&mut self) -> Result<Vec<AssignStep>, Diagnostic> {
        let mut steps = Vec::new();
        loop {
            if self.consume_text(".") {
                steps.push(AssignStep::Field(self.read_identifier()?));
            } else if self.consume_text("[") {
                let index = self.parse_nested(Self::parse_expression)?;
                self.expect_text("]", ParserError::ClosingBracket)?;
                steps.push(AssignStep::Index(index));
            } else {
                break;
            }
        }
        Ok(steps)
    }

    // ====== parse_return ====== //
    pub fn parse_return(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        self.token_index += 1;
        let value = if self.read_current_text() == ";" {
            None
        } else {
            Some(self.parse_expression()?)
        };
        self.add_statement(StatementKind::Return(value), start)
    }

    // ====== parse_call_or_increment ====== //
    pub fn parse_call_or_increment(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        if self
            .tokens
            .get(self.token_index + 1)
            .is_some_and(|token| token.read_text(self.source) == "++")
        {
            let name = self.read_identifier()?;
            self.token_index += 1;
            return self.add_statement(StatementKind::Increment(name), start);
        }
        let expression = self.parse_expression()?;
        if !matches!(
            self.program.expressions[expression].kind,
            ExpressionKind::Call { .. }
        ) {
            return Err(self.create_error(ParserError::Statement));
        }
        self.add_statement(StatementKind::Call(expression), start)
    }
}

// ====== build_assignment_kind ====== //
fn build_assignment_kind(
    name: String,
    steps: Vec<AssignStep>,
    value: crate::abstract_syntax_tree::ExpressionId,
) -> StatementKind {
    if steps.is_empty() {
        return StatementKind::Assign { name, value };
    }
    let has_index = steps
        .iter()
        .any(|step| matches!(step, AssignStep::Index(_)));
    if has_index {
        return StatementKind::AssignPath { name, steps, value };
    }
    let fields = steps
        .into_iter()
        .filter_map(|step| match step {
            AssignStep::Field(field) => Some(field),
            AssignStep::Index(_) => None,
        })
        .collect();
    StatementKind::AssignField {
        name,
        fields,
        value,
    }
}
