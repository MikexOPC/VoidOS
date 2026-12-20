use super::machine::Machine;
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::control_flow::{FlowPathStep, Step, StepKind};
use crate::runtime::ExecutionResult;
use crate::runtime::structure::{
    RuntimePathStep, copy_value, create_struct_value, read_array_index, read_field_path,
    read_field_value, write_field_path, write_runtime_path,
};
use crate::runtime::value::Value;

impl Machine<'_> {
    // ====== execute_field_step ====== //
    pub fn execute_field_step(&mut self, step: &Step) -> ExecutionResult<()> {
        match &step.kind {
            StepKind::LoadField {
                target,
                binding,
                path,
            } => self.load_field(*target, (*binding, path), true),
            StepKind::BorrowField {
                target,
                binding,
                path,
                ..
            } => self.load_field(*target, (*binding, path), false),
            StepKind::StoreField {
                binding,
                path,
                source,
            } => self.store_field((*binding, path), *source),
            StepKind::Construct { target, fields, .. } => self.construct_struct(*target, fields),
            StepKind::ConstructArray { target, elements } => {
                self.construct_array(*target, elements)
            }
            StepKind::RepeatArray {
                target,
                value,
                count,
            } => self.repeat_array(*target, *value, *count),
            StepKind::LoadIndex {
                target,
                array,
                index,
            } => self.load_index(*target, *array, *index),
            StepKind::LoadFieldOf {
                target,
                object,
                field,
            } => self.load_field_of(*target, *object, *field),
            StepKind::StorePath {
                binding,
                path,
                source,
            } => self.store_path(*binding, path, *source),
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }

    // ====== load_field ====== //
    fn load_field(
        &mut self,
        target: usize,
        place: (usize, &[usize]),
        is_copy: bool,
    ) -> ExecutionResult<()> {
        let (binding, path) = place;
        let root = self.read_binding(binding)?;
        let value = read_field_path(&root, path)
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        let value = if is_copy {
            copy_value(
                &value,
                (&self.array_budget, &self.struct_budget),
                (
                    self.limits.maximum_array_elements,
                    self.limits.maximum_struct_fields,
                ),
            )
            .map_err(|error| self.create_error(error))?
        } else {
            value
        };
        self.store_temporary(target, value)
    }

    // ====== store_field ====== //
    fn store_field(&mut self, place: (usize, &[usize]), source: usize) -> ExecutionResult<()> {
        let (binding, path) = place;
        let value = self.take_temporary(source)?;
        let root = self.read_binding(binding)?;
        if self.program.bindings[binding].is_constant {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        write_field_path(&root, path, value)
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))
    }

    // ====== construct_struct ====== //
    fn construct_struct(&mut self, target: usize, fields: &[usize]) -> ExecutionResult<()> {
        let mut values = Vec::with_capacity(fields.len());
        for &field in fields {
            values.push(self.take_temporary(field)?);
        }
        let built = create_struct_value(
            values,
            &self.struct_budget,
            self.limits.maximum_struct_fields,
        )
        .map_err(|error| self.create_error(error))?;
        self.store_temporary(target, built)
    }

    // ====== construct_array ====== //
    fn construct_array(&mut self, target: usize, elements: &[usize]) -> ExecutionResult<()> {
        let mut values = Vec::with_capacity(elements.len());
        for &element in elements {
            values.push(self.take_temporary(element)?);
        }
        let storage = self
            .array_budget
            .allocate_array(values, self.limits.maximum_array_elements)
            .ok_or_else(|| self.create_error(RuntimeError::ArrayLimit))?;
        self.store_temporary(target, Value::Array(storage))
    }

    // ====== repeat_array ====== //
    fn repeat_array(
        &mut self,
        target: usize,
        value_temp: usize,
        count: usize,
    ) -> ExecutionResult<()> {
        let seed = self.take_temporary(value_temp)?;
        let mut values = Vec::with_capacity(count);
        for index in 0..count {
            if index + 1 == count {
                values.push(seed.clone());
            } else {
                let cloned = copy_value(
                    &seed,
                    (&self.array_budget, &self.struct_budget),
                    (
                        self.limits.maximum_array_elements,
                        self.limits.maximum_struct_fields,
                    ),
                )
                .map_err(|error| self.create_error(error))?;
                values.push(cloned);
            }
        }
        let storage = self
            .array_budget
            .allocate_array(values, self.limits.maximum_array_elements)
            .ok_or_else(|| self.create_error(RuntimeError::ArrayLimit))?;
        self.store_temporary(target, Value::Array(storage))
    }

    // ====== load_index ====== //
    fn load_index(
        &mut self,
        target: usize,
        array_temp: usize,
        index_temp: usize,
    ) -> ExecutionResult<()> {
        let array = self.take_temporary(array_temp)?;
        let Value::Integer(index) = self.take_temporary(index_temp)? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let element = read_array_index(&array, index).map_err(|error| self.create_error(error))?;
        let copied = copy_value(
            &element,
            (&self.array_budget, &self.struct_budget),
            (
                self.limits.maximum_array_elements,
                self.limits.maximum_struct_fields,
            ),
        )
        .map_err(|error| self.create_error(error))?;
        self.store_temporary(target, copied)
    }

    // ====== load_field_of ====== //
    fn load_field_of(
        &mut self,
        target: usize,
        object_temp: usize,
        field: usize,
    ) -> ExecutionResult<()> {
        let object = self.take_temporary(object_temp)?;
        let value = read_field_value(&object, field)
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        let copied = copy_value(
            &value,
            (&self.array_budget, &self.struct_budget),
            (
                self.limits.maximum_array_elements,
                self.limits.maximum_struct_fields,
            ),
        )
        .map_err(|error| self.create_error(error))?;
        self.store_temporary(target, copied)
    }

    // ====== store_path ====== //
    fn store_path(
        &mut self,
        binding: usize,
        path: &[FlowPathStep],
        source: usize,
    ) -> ExecutionResult<()> {
        let mut runtime_path = Vec::with_capacity(path.len());
        for step in path {
            let resolved = match step {
                FlowPathStep::Field(field) => RuntimePathStep::Field(*field),
                FlowPathStep::Index(index_temp) => {
                    let Value::Integer(index) = self.take_temporary(*index_temp)? else {
                        return Err(self.create_error(RuntimeError::Unsupported));
                    };
                    RuntimePathStep::Index(index)
                }
            };
            runtime_path.push(resolved);
        }
        let value = self.take_temporary(source)?;
        let root = self.read_binding(binding)?;
        if self.program.bindings[binding].is_constant {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        write_runtime_path(&root, &runtime_path, value).map_err(|error| self.create_error(error))
    }
}
