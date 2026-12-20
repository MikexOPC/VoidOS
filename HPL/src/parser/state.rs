use super::{HARD_MAXIMUM_DEPTH, ParseLimits};
use crate::abstract_syntax_tree::{
    Expression, ExpressionId, ExpressionKind, Program, Statement, StatementId, StatementKind,
};
use crate::diagnostics::{Diagnostic, ParserError, Position, Span};
use crate::lexer::Token;

pub(super) struct Parser<'source> {
    pub source: &'source str,
    pub tokens: &'source [Token],
    pub token_index: usize,
    pub program: Program,
    pub diagnostics: Vec<Diagnostic>,
    pub limits: ParseLimits,
    pub depth: usize,
    pub end_position: Position,
}

impl<'source> Parser<'source> {
    // ====== new ====== //
    pub fn new(source: &'source str, tokens: &'source [Token], mut limits: ParseLimits) -> Self {
        limits.maximum_depth = limits.maximum_depth.min(HARD_MAXIMUM_DEPTH);
        limits.maximum_errors = limits.maximum_errors.max(1);
        Self {
            source,
            tokens,
            token_index: 0,
            program: Program::default(),
            diagnostics: Vec::new(),
            limits,
            depth: 0,
            end_position: calculate_end_position(source),
        }
    }

    // ====== parse_nested ====== //
    pub fn parse_nested<ResultValue>(
        &mut self,
        operation: impl FnOnce(&mut Self) -> Result<ResultValue, Diagnostic>,
    ) -> Result<ResultValue, Diagnostic> {
        if self.depth >= self.limits.maximum_depth {
            return Err(self.create_error(ParserError::DepthLimit));
        }
        self.depth += 1;
        let result = operation(self);
        self.depth -= 1;
        result
    }

    // ====== ensure_node_budget ====== //
    pub fn ensure_node_budget(&self) -> Result<(), Diagnostic> {
        let node_count = self.program.expressions.len()
            + self.program.imports.len()
            + self.program.statements.len()
            + self.program.functions.len();
        if node_count >= self.limits.maximum_nodes {
            return Err(self.create_error(ParserError::NodeLimit));
        }
        Ok(())
    }

    // ====== add_expression ====== //
    pub fn add_expression(
        &mut self,
        kind: ExpressionKind,
        span: Span,
    ) -> Result<ExpressionId, Diagnostic> {
        self.ensure_node_budget()?;
        let identifier = self.program.expressions.len();
        self.program.expressions.push(Expression { kind, span });
        Ok(identifier)
    }

    // ====== add_statement ====== //
    pub fn add_statement(
        &mut self,
        kind: StatementKind,
        start: crate::diagnostics::Position,
    ) -> Result<StatementId, Diagnostic> {
        self.ensure_node_budget()?;
        let identifier = self.program.statements.len();
        self.program.statements.push(Statement {
            kind,
            span: self.span_from(start),
        });
        Ok(identifier)
    }
}

// ====== calculate_end_position ====== //
fn calculate_end_position(source: &str) -> Position {
    let mut position = Position::default();
    let mut characters = source.chars().peekable();
    while let Some(character) = characters.next() {
        position.byte_offset += character.len_utf8();
        if character == '\u{feff}' && position.byte_offset == character.len_utf8() {
            continue;
        }
        if character == '\r' && characters.peek() == Some(&'\n') {
            characters.next();
            position.byte_offset += 1;
        }
        if matches!(character, '\r' | '\n') {
            position.line_number += 1;
            position.column_number = 1;
        } else {
            position.column_number += 1;
        }
    }
    position
}
