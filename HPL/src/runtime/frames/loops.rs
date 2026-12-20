use super::LoopState;
use crate::abstract_syntax_tree::{StatementId, StatementKind};
use crate::diagnostics::RuntimeError;
use crate::runtime::{ExecutionResult, state::Machine, task::Task, value::Value};

impl Machine<'_> {
    // ====== start_loop ====== //
    pub fn start_loop(&mut self, identifier: StatementId) -> ExecutionResult<()> {
        let depth = self
            .frames
            .last()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?
            .scopes
            .len();
        let initializer = match self.analysis.program.statements[identifier].kind {
            StatementKind::For { initializer, .. } => {
                self.enter_scope()?;
                Some(initializer)
            }
            _ => None,
        };
        let state = LoopState {
            statement: identifier,
            task_base: self.tasks.len(),
            scope_depth: depth,
            iteration_scope_depth: depth + usize::from(initializer.is_some()),
        };
        let Some(frame) = self.frames.last_mut() else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        frame.loops.push(state);
        self.push_task(Task::LoopCheck(identifier))?;
        if let Some(initializer) = initializer {
            self.push_task(Task::Statement(initializer))?;
        }
        Ok(())
    }

    // ====== check_loop ====== //
    pub fn check_loop(&mut self, identifier: StatementId) -> ExecutionResult<()> {
        let condition = match self.analysis.program.statements[identifier].kind {
            StatementKind::For { condition, .. } | StatementKind::While { condition, .. } => {
                condition
            }
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        };
        self.push_task(Task::LoopDecision(identifier))?;
        self.push_task(Task::Evaluate(condition))
    }

    // ====== decide_loop ====== //
    pub fn decide_loop(&mut self, identifier: StatementId) -> ExecutionResult<()> {
        match self.pop_value()? {
            Value::Boolean(false) => return self.finish_loop(),
            Value::Boolean(true) => {}
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        }
        let body = match self.analysis.program.statements[identifier].kind {
            StatementKind::For { body, .. } | StatementKind::While { body, .. } => body,
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        };
        self.push_task(Task::LoopStep(identifier))?;
        self.push_task(Task::Statement(body))
    }

    // ====== step_loop ====== //
    pub fn step_loop(&mut self, identifier: StatementId) -> ExecutionResult<()> {
        self.push_task(Task::LoopCheck(identifier))?;
        if let StatementKind::For { update, .. } = self.analysis.program.statements[identifier].kind
        {
            self.push_task(Task::Statement(update))?;
        }
        Ok(())
    }

    // ====== finish_loop ====== //
    pub fn finish_loop(&mut self) -> ExecutionResult<()> {
        let state = self
            .frames
            .last_mut()
            .and_then(|frame| frame.loops.pop())
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        self.tasks.truncate(state.task_base);
        self.restore_scopes(state.scope_depth)
    }

    // ====== continue_loop ====== //
    pub fn continue_loop(&mut self) -> ExecutionResult<()> {
        let state = self
            .frames
            .last()
            .and_then(|frame| frame.loops.last())
            .copied()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        self.tasks.truncate(state.task_base);
        self.restore_scopes(state.iteration_scope_depth)?;
        self.push_task(Task::LoopStep(state.statement))
    }
}
