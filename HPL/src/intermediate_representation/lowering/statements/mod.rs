mod control_flow;
mod simple;
use super::{LoweringResult, state::Builder};
use crate::abstract_syntax_tree::StatementKind as SourceStatement;

pub(super) enum StatementWork {
    Visit(usize),
    FinishFor(usize),
    LeaveScope,
    LeaveLoop,
}

impl Builder<'_> {
    // ====== lower_statements ====== //
    pub fn lower_statements(&mut self, identifier: usize) -> LoweringResult<()> {
        let mut pending = vec![StatementWork::Visit(identifier)];
        while let Some(work) = pending.pop() {
            match work {
                StatementWork::Visit(child) => self.lower_statement(child, &mut pending)?,
                StatementWork::FinishFor(child) => self.finish_for_header(child)?,
                StatementWork::LeaveScope => self.leave_scope(),
                StatementWork::LeaveLoop => {
                    self.loops.pop();
                }
            }
        }
        Ok(())
    }

    // ====== lower_statement ====== //
    fn lower_statement(
        &mut self,
        identifier: usize,
        pending: &mut Vec<StatementWork>,
    ) -> LoweringResult<()> {
        let kind = &self.analysis.program.statements[identifier].kind;
        if matches!(
            kind,
            SourceStatement::Block(_)
                | SourceStatement::If { .. }
                | SourceStatement::While { .. }
                | SourceStatement::For { .. }
                | SourceStatement::When { .. }
        ) {
            return self.schedule_control_statement(identifier, pending);
        }
        self.lower_simple_statement(identifier)
    }
}
