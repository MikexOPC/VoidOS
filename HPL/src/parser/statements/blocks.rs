use crate::abstract_syntax_tree::{StatementId, StatementKind};
use crate::diagnostics::{Diagnostic, ErrorKind, ParserError};
use crate::parser::state::Parser;

impl Parser<'_> {
    // ====== parse_block ====== //
    pub fn parse_block(&mut self) -> Result<StatementId, Diagnostic> {
        self.parse_nested(|parser| parser.parse_block_body())
    }

    // ====== parse_block_body ====== //
    fn parse_block_body(&mut self) -> Result<StatementId, Diagnostic> {
        let start = self.read_current_span().start;
        self.expect_text("{", ParserError::OpeningBrace)?;
        let mut statements = Vec::new();
        while self.token_index < self.tokens.len()
            && self.read_current_text() != "}"
            && self.diagnostics.len() < self.limits.maximum_errors
        {
            if self.read_current_text() == "function" || self.is_main_start() {
                break;
            }
            self.parse_block_statement(&mut statements)?;
        }
        self.expect_text("}", ParserError::ClosingBrace)?;
        self.add_statement(StatementKind::Block(statements), start)
    }

    // ====== parse_block_statement ====== //
    fn parse_block_statement(
        &mut self,
        statements: &mut Vec<StatementId>,
    ) -> Result<(), Diagnostic> {
        let start_index = self.token_index;
        match self.parse_statement() {
            Ok(statement) => statements.push(statement),
            Err(diagnostic) => {
                if matches!(
                    diagnostic.kind,
                    ErrorKind::Parser(ParserError::DepthLimit | ParserError::NodeLimit)
                ) {
                    return Err(diagnostic);
                }
                self.diagnostics.push(diagnostic);
                self.recover_statement(start_index);
            }
        }
        Ok(())
    }
}
