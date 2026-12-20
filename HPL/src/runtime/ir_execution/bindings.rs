use super::{frame::Frame, state::Machine};
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::{AccessMode, BindingOwner, PrimitiveType};
use crate::runtime::{ExecutionResult, structure::copy_value, value::Value};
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
                .filter(|frame| frame.function == function)
                .and_then(|frame| frame.bindings.get(&identifier)),
        };
        value
            .cloned()
            .ok_or_else(|| self.create_error(RuntimeError::UninitializedVariable))
    }

    // ====== write_binding ====== //
    pub fn write_binding(&mut self, identifier: usize, value: Value) -> ExecutionResult<()> {
        let error = self.create_error(RuntimeError::UninitializedVariable);
        let binding = self.find_writable_binding(identifier)?;
        *binding.ok_or(error)? = value;
        Ok(())
    }

    // ====== find_writable_binding ====== //
    pub fn find_writable_binding(
        &mut self,
        identifier: usize,
    ) -> ExecutionResult<Option<&mut Value>> {
        let metadata = &self.program.bindings[identifier];
        if metadata.is_constant {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        Ok(resolve_destination(
            &mut self.frames,
            &mut self.globals,
            (identifier, metadata.owner),
        ))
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
            .filter(|frame| frame.function == function)
            .and_then(|frame| frame.bindings.get_mut(&identifier)),
    }
}

impl Machine<'_> {
    // ====== use_binding ====== //
    pub fn use_binding(&mut self, identifier: usize) -> ExecutionResult<Value> {
        let metadata = &self.program.bindings[identifier];
        let is_owned = metadata.access == AccessMode::Owned;
        if is_owned
            && matches!(
                metadata.value_type,
                PrimitiveType::Struct(_) | PrimitiveType::Array { .. }
            )
            && !self.program.is_move_type(metadata.value_type)
        {
            let value = self.read_binding(identifier)?;
            return copy_value(
                &value,
                (&self.array_budget, &self.struct_budget),
                (
                    self.limits.maximum_array_elements,
                    self.limits.maximum_struct_fields,
                ),
            )
            .map_err(|error| self.create_error(error));
        }
        let is_move = is_owned && self.program.is_move_type(metadata.value_type);
        if !is_move {
            return self.read_binding(identifier);
        }
        let error = self.create_error(RuntimeError::Unsupported);
        let slot = resolve_destination(
            &mut self.frames,
            &mut self.globals,
            (identifier, metadata.owner),
        )
        .ok_or(error.clone())?;
        match std::mem::replace(slot, Value::Void) {
            Value::Void => Err(error),
            value => Ok(value),
        }
    }
}
