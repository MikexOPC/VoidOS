use super::super::state::Machine;
use crate::diagnostics::RuntimeError;
use crate::runtime::ExecutionResult;

impl Machine<'_> {
    // ====== enter_scope ====== //
    pub fn enter_scope(&mut self) -> ExecutionResult<()> {
        let error = self.create_error(RuntimeError::Unsupported);
        self.frames.last_mut().ok_or(error)?.scopes.push(Vec::new());
        Ok(())
    }

    // ====== leave_scope ====== //
    pub fn leave_scope(&mut self) -> ExecutionResult<()> {
        let error = self.create_error(RuntimeError::Unsupported);
        let frame = self.frames.last_mut().ok_or(error.clone())?;
        if frame.scopes.len() <= 1 {
            return Err(error);
        }
        let bindings = frame.scopes.pop().ok_or(error.clone())?;
        self.live_bindings = self
            .live_bindings
            .checked_sub(bindings.len())
            .ok_or(error.clone())?;
        for identifier in bindings {
            frame.bindings.remove(&identifier).ok_or(error.clone())?;
        }
        Ok(())
    }

    // ====== restore_scopes ====== //
    pub fn restore_scopes(&mut self, depth: usize) -> ExecutionResult<()> {
        while self
            .frames
            .last()
            .is_some_and(|frame| frame.scopes.len() > depth)
        {
            self.leave_scope()?;
        }
        Ok(())
    }
}
