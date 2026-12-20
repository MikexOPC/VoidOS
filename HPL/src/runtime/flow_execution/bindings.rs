use super::machine::{Frame, Machine};
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::BindingOwner;
use crate::runtime::{ExecutionResult, value::Value};
use std::collections::BTreeMap;

impl Machine<'_> {
    // ====== declare_binding ====== //
    pub fn declare_binding(&mut self, identifier: usize, value: Value) -> ExecutionResult<()> {
        if self.live_bindings >= self.limits.maximum_bindings {
            return Err(self.create_error(RuntimeError::ResourceLimit));
        }
        let previous = if self.program.bindings[identifier].owner == BindingOwner::Global {
            self.globals.insert(identifier, value)
        } else {
            let error = self.create_error(RuntimeError::Unsupported);
            let frame = self.frames.last_mut().ok_or(error.clone())?;
            frame.scopes.last_mut().ok_or(error)?.push(identifier);
            frame.bindings.insert(identifier, value)
        };
        if previous.is_some() {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        self.live_bindings = self
            .live_bindings
            .checked_add(1)
            .ok_or_else(|| self.create_error(RuntimeError::ResourceLimit))?;
        Ok(())
    }

    // ====== read_binding ====== //
    pub fn read_binding(&self, identifier: usize) -> ExecutionResult<Value> {
        let value = match self.program.bindings[identifier].owner {
            BindingOwner::Global => self.globals.get(&identifier),
            BindingOwner::Local(function) | BindingOwner::Parameter(function) => self
                .frames
                .last()
                .filter(|frame| frame.function == Some(function))
                .and_then(|frame| frame.bindings.get(&identifier)),
        };
        value
            .cloned()
            .ok_or_else(|| self.create_error(RuntimeError::UninitializedVariable))
    }

    // ====== write_binding ====== //
    pub fn write_binding(&mut self, identifier: usize, value: Value) -> ExecutionResult<()> {
        let metadata = &self.program.bindings[identifier];
        if metadata.is_constant {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        let error = self.create_error(RuntimeError::UninitializedVariable);
        let destination = resolve_destination(
            &mut self.frames,
            &mut self.globals,
            (identifier, metadata.owner),
        );
        *destination.ok_or(error)? = value;
        Ok(())
    }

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
}

// ====== resolve_destination ====== //
pub(super) fn resolve_destination<'bindings>(
    frames: &'bindings mut [Frame],
    globals: &'bindings mut BTreeMap<usize, Value>,
    binding: (usize, BindingOwner),
) -> Option<&'bindings mut Value> {
    let (identifier, owner) = binding;
    match owner {
        BindingOwner::Global => globals.get_mut(&identifier),
        BindingOwner::Local(function) | BindingOwner::Parameter(function) => frames
            .last_mut()
            .filter(|frame| frame.function == Some(function))
            .and_then(|frame| frame.bindings.get_mut(&identifier)),
    }
}

impl Machine<'_> {
    // ====== take_binding ====== //
    pub fn take_binding(&mut self, identifier: usize) -> ExecutionResult<Value> {
        let owner = self.program.bindings[identifier].owner;
        let error = self.create_error(RuntimeError::Unsupported);
        let slot = resolve_destination(&mut self.frames, &mut self.globals, (identifier, owner))
            .ok_or(error.clone())?;
        match std::mem::replace(slot, Value::Void) {
            Value::Void => Err(error),
            value => Ok(value),
        }
    }
}
