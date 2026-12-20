use super::super::{frame::LoopState, state::Machine, task::Task};
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::InstructionKind;
use crate::runtime::{ExecutionResult, value::Value};

impl Machine<'_> {
    // ====== start_loop ====== //
    pub fn start_loop(&mut self, identifier: usize) -> ExecutionResult<()> {
        let depth = self.read_scope_depth()?;
        let initializer = match self.program.instructions[identifier].kind {
            InstructionKind::For { initializer, .. } => {
                self.enter_scope()?;
                Some(initializer)
            }
            _ => None,
        };
        let iteration_scope_depth = depth
            .checked_add(usize::from(initializer.is_some()))
            .ok_or_else(|| self.create_error(RuntimeError::ResourceLimit))?;
        let state = LoopState {
            instruction: identifier,
            task_base: self.tasks.len(),
            scope_depth: depth,
            iteration_scope_depth,
        };
        let error = self.create_error(RuntimeError::Unsupported);
        self.frames.last_mut().ok_or(error)?.loops.push(state);
        self.push_task(Task::LoopCheck(identifier))?;
        if let Some(initializer) = initializer {
            self.push_task(Task::Instruction(initializer))?;
        }
        Ok(())
    }

    // ====== read_scope_depth ====== //
    fn read_scope_depth(&self) -> ExecutionResult<usize> {
        self.frames
            .last()
            .map(|frame| frame.scopes.len())
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))
    }

    // ====== check_loop ====== //
    pub fn check_loop(&mut self, identifier: usize) -> ExecutionResult<()> {
        let condition = match self.program.instructions[identifier].kind {
            InstructionKind::While { condition, .. } | InstructionKind::For { condition, .. } => {
                condition
            }
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        };
        self.push_task(Task::LoopDecision(identifier))?;
        self.push_task(Task::Evaluate(condition))
    }

    // ====== decide_loop ====== //
    pub fn decide_loop(&mut self, identifier: usize) -> ExecutionResult<()> {
        match self.pop_value()? {
            Value::Boolean(false) => return self.finish_loop(),
            Value::Boolean(true) => {}
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        }
        let body = match self.program.instructions[identifier].kind {
            InstructionKind::While { body, .. } | InstructionKind::For { body, .. } => body,
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        };
        self.push_task(Task::LoopStep(identifier))?;
        self.push_task(Task::Instruction(body))
    }

    // ====== step_loop ====== //
    pub fn step_loop(&mut self, identifier: usize) -> ExecutionResult<()> {
        self.push_task(Task::LoopCheck(identifier))?;
        if let InstructionKind::For { update, .. } = self.program.instructions[identifier].kind {
            self.push_task(Task::Instruction(update))?;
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
        self.push_task(Task::LoopStep(state.instruction))
    }

    // ====== check_loop_target ====== //
    pub fn check_loop_target(&self, identifier: usize) -> ExecutionResult<()> {
        if self
            .frames
            .last()
            .and_then(|frame| frame.loops.last())
            .is_some_and(|state| state.instruction == identifier)
        {
            return Ok(());
        }
        Err(self.create_error(RuntimeError::Unsupported))
    }
}
