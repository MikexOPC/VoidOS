use super::super::{state::Machine, task::Task};
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::{ExpressionKind, InstructionKind, PathStep};
use crate::runtime::ExecutionResult;
use crate::runtime::structure::{
    RuntimePathStep, copy_value, create_struct_value, read_array_index, read_field_path,
    read_field_value, write_field_path, write_runtime_path,
};
use crate::runtime::value::Value;

impl Machine<'_> {
    // ====== evaluate_struct_expression ====== //
    pub fn evaluate_struct_expression(&mut self, identifier: usize) -> ExecutionResult<()> {
        match &self.program.expressions[identifier].kind {
            ExpressionKind::Construct { fields, .. } => {
                self.schedule_construction(identifier, fields)
            }
            ExpressionKind::ConstructArray(elements) => {
                self.schedule_array_construction(identifier, elements)
            }
            ExpressionKind::RepeatArray { value, .. } => {
                self.push_task(Task::RepeatArray(identifier))?;
                self.push_task(Task::Evaluate(*value))
            }
            ExpressionKind::LoadIndex { array, index } => {
                self.push_task(Task::LoadIndex(identifier))?;
                self.push_task(Task::Evaluate(*index))?;
                self.push_task(Task::Evaluate(*array))
            }
            ExpressionKind::LoadFieldOf { object, .. } => {
                self.push_task(Task::LoadFieldOf(identifier))?;
                self.push_task(Task::Evaluate(*object))
            }
            _ => self.evaluate_field_place(identifier),
        }
    }

    // ====== evaluate_field_place ====== //
    pub fn evaluate_field_place(&mut self, identifier: usize) -> ExecutionResult<()> {
        let (binding, path, is_copy) = match &self.program.expressions[identifier].kind {
            ExpressionKind::LoadField { binding, path } => (*binding, path, true),
            ExpressionKind::SharedFieldBorrow { binding, path }
            | ExpressionKind::ExclusiveFieldBorrow { binding, path } => (*binding, path, false),
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        };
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
        self.push_value(value)
    }

    // ====== schedule_construction ====== //
    pub fn schedule_construction(
        &mut self,
        identifier: usize,
        fields: &[usize],
    ) -> ExecutionResult<()> {
        self.push_task(Task::Construct(identifier))?;
        for &field in fields.iter().rev() {
            self.push_task(Task::Evaluate(field))?;
        }
        Ok(())
    }

    // ====== schedule_array_construction ====== //
    fn schedule_array_construction(
        &mut self,
        identifier: usize,
        elements: &[usize],
    ) -> ExecutionResult<()> {
        self.push_task(Task::ConstructArray(identifier))?;
        for &element in elements.iter().rev() {
            self.push_task(Task::Evaluate(element))?;
        }
        Ok(())
    }

    // ====== execute_construction ====== //
    pub fn execute_construction(&mut self, identifier: usize) -> ExecutionResult<()> {
        let ExpressionKind::Construct { fields, .. } = &self.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let mut values = Vec::with_capacity(fields.len());
        for _ in 0..fields.len() {
            values.push(self.pop_value()?);
        }
        values.reverse();
        let built = create_struct_value(
            values,
            &self.struct_budget,
            self.limits.maximum_struct_fields,
        )
        .map_err(|error| self.create_error(error))?;
        self.push_value(built)
    }

    // ====== execute_array_construction ====== //
    pub fn execute_array_construction(&mut self, identifier: usize) -> ExecutionResult<()> {
        let ExpressionKind::ConstructArray(elements) = &self.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let mut values = Vec::with_capacity(elements.len());
        for _ in 0..elements.len() {
            values.push(self.pop_value()?);
        }
        values.reverse();
        let storage = self
            .array_budget
            .allocate_array(values, self.limits.maximum_array_elements)
            .ok_or_else(|| self.create_error(RuntimeError::ArrayLimit))?;
        self.push_value(Value::Array(storage))
    }

    // ====== execute_array_repeat ====== //
    pub fn execute_array_repeat(&mut self, identifier: usize) -> ExecutionResult<()> {
        let ExpressionKind::RepeatArray { count, .. } = self.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let seed = self.pop_value()?;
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
        self.push_value(Value::Array(storage))
    }

    // ====== execute_load_index ====== //
    pub fn execute_load_index(&mut self, _identifier: usize) -> ExecutionResult<()> {
        let Value::Integer(index) = self.pop_value()? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let array = self.pop_value()?;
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
        self.push_value(copied)
    }

    // ====== execute_load_field_of ====== //
    pub fn execute_load_field_of(&mut self, identifier: usize) -> ExecutionResult<()> {
        let ExpressionKind::LoadFieldOf { field, .. } = self.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let object = self.pop_value()?;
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
        self.push_value(copied)
    }

    // ====== execute_field_store ====== //
    pub fn execute_field_store(&mut self, identifier: usize) -> ExecutionResult<()> {
        let InstructionKind::StoreField { binding, path, .. } =
            &self.program.instructions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let value = self.pop_value()?;
        let root = self.read_binding(*binding)?;
        self.check_field_store_target(*binding)?;
        write_field_path(&root, path, value)
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))
    }

    // ====== execute_path_store ====== //
    pub fn execute_path_store(&mut self, identifier: usize) -> ExecutionResult<()> {
        let InstructionKind::StorePath { binding, path, .. } =
            &self.program.instructions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let value = self.pop_value()?;
        let mut runtime_path = Vec::with_capacity(path.len());
        for step in path.iter().rev() {
            let resolved = match step {
                PathStep::Field(field) => RuntimePathStep::Field(*field),
                PathStep::Index(_) => {
                    let Value::Integer(index) = self.pop_value()? else {
                        return Err(self.create_error(RuntimeError::Unsupported));
                    };
                    RuntimePathStep::Index(index)
                }
            };
            runtime_path.push(resolved);
        }
        runtime_path.reverse();
        let root = self.read_binding(*binding)?;
        self.check_field_store_target(*binding)?;
        write_runtime_path(&root, &runtime_path, value).map_err(|error| self.create_error(error))
    }

    // ====== check_field_store_target ====== //
    fn check_field_store_target(&self, binding: usize) -> ExecutionResult<()> {
        if self.program.bindings[binding].is_constant {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        Ok(())
    }
}
