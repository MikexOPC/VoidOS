mod blocks;
mod control_flow;
mod simple;
use super::state::Parser;
use crate::abstract_syntax_tree::{StatementId, StatementKind};
use crate::diagnostics::{Diagnostic, ParserError};

impl Parser<'_> {
    // ====== parse_statement ====== //
    pub fn parse_statement(&mut self) -> Result<StatementId, Diagnostic> {
        match self.read_current_text() {
            "{" => self.parse_block(),
            "if" => self.parse_if(),
            "while" => self.parse_while(),
            "for" => self.parse_for(),
            "when" => self.parse_when(),
            _ => self.parse_terminated_statement(),
        }
    }

    // ====== parse_terminated_statement ====== //
    fn parse_terminated_statement(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        let statement = match self.read_current_text() {
            "return" => self.parse_return()?,
            "let" => self.parse_assignment()?,
            "break" => {
                self.token_index += 1;
                self.add_statement(StatementKind::Break, start)?
            }
            "continue" => {
                self.token_index += 1;
                self.add_statement(StatementKind::Continue, start)?
            }
            _ if self.is_variable_start() => self.parse_variable()?,
            _ => self.parse_call_or_increment()?,
        };
        self.expect_text(";", ParserError::Semicolon)?;
        self.program.statements[statement].span = self.span_from(start);
        Ok(statement)
    }
}
