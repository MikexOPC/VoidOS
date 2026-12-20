use super::Binding;
use crate::diagnostics::RuntimeError;
use crate::runtime::{ExecutionResult, state::Machine, value::Value};
use std::collections::BTreeMap;

impl<'program> Machine<'program> {
    // ====== declare_binding ====== //
    pub fn declare_binding(
        &mut self,
        name: &'program str,
        binding: Binding,
    ) -> ExecutionResult<()> {
        if self.live_bindings >= self.limits.maximum_bindings {
            return Err(self.create_error(RuntimeError::ResourceLimit));
        }
        let scope = if let Some(frame) = self.frames.last_mut() {
            frame.scopes.last_mut()
        } else {
            Some(&mut self.globals)
        };
        let Some(scope) = scope else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if scope.contains_key(name) {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        scope.insert(name, binding);
        self.live_bindings = self
            .live_bindings
            .checked_add(1)
            .ok_or_else(|| self.create_error(RuntimeError::ResourceLimit))?;
        Ok(())
    }

    // ====== read_binding ====== //
    pub fn read_binding(&self, name: &str) -> ExecutionResult<Binding> {
        if let Some(frame) = self.frames.last() {
            for scope in frame.scopes.iter().rev() {
                if let Some(binding) = scope.get(name) {
                    return Ok(binding.clone());
                }
            }
        }
        self.globals
            .get(name)
            .cloned()
            .ok_or_else(|| self.create_error(RuntimeError::UninitializedVariable))
    }

    // ====== write_binding ====== //
    pub fn write_binding(&mut self, name: &str, value: Value) -> ExecutionResult<()> {
        if self.read_binding(name)?.is_constant {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        if let Some(frame) = self.frames.last_mut() {
            for scope in frame.scopes.iter_mut().rev() {
                if let Some(binding) = scope.get_mut(name) {
                    binding.value = value;
                    return Ok(());
                }
            }
        }
        if let Some(binding) = self.globals.get_mut(name) {
            binding.value = value;
            return Ok(());
        }
        Err(self.create_error(RuntimeError::UninitializedVariable))
    }

    // ====== enter_scope ====== //
    pub fn enter_scope(&mut self) -> ExecutionResult<()> {
        let Some(frame) = self.frames.last_mut() else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        frame.scopes.push(BTreeMap::new());
        Ok(())
    }

    // ====== leave_scope ====== //
    pub fn leave_scope(&mut self) -> ExecutionResult<()> {
        let Some(frame) = self.frames.last_mut() else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if frame.scopes.len() <= 1 {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        let scope = frame
            .scopes
            .pop()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        self.live_bindings = self
            .live_bindings
            .checked_sub(scope.len())
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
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
