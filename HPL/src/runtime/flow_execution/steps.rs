use super::machine::Machine;
use crate::diagnostics::RuntimeError;
use crate::integer_kind::FloatKind;
use crate::intermediate_representation::control_flow::{Step, StepKind, TemporaryId};
use crate::intermediate_representation::{Constant, PrimitiveType};
use crate::runtime::{ExecutionResult, structure::copy_value, value::Value};

impl Machine<'_> {
    // ====== execute_step ====== //
    pub fn execute_step(&mut self, step: &Step) -> ExecutionResult<()> {
        match &step.kind {
            StepKind::LoadConstant { target, value } => {
                let target_type = self.read_temporary_type(*target)?;
                let value = self.create_constant(value, target_type)?;
                self.store_temporary(*target, value)
            }
            StepKind::LoadBinding { target, binding } => {
                let value = self.read_binding(*binding)?;
                let copied = copy_value(
                    &value,
                    (&self.array_budget, &self.struct_budget),
                    (
                        self.limits.maximum_array_elements,
                        self.limits.maximum_struct_fields,
                    ),
                )
                .map_err(|error| self.create_error(error))?;
                self.store_temporary(*target, copied)
            }
            StepKind::CheckedNegate { target, operand } => self.execute_negation(*target, *operand),
            StepKind::LogicalNot { target, operand } => self.execute_logical_not(*target, *operand),
            StepKind::BitwiseNot { target, operand } => self.execute_bitwise_not(*target, *operand),
            StepKind::Binary {
                target,
                operator,
                left,
                right,
            } => self.execute_binary(*target, *operator, (*left, *right)),
            StepKind::Call { .. } | StepKind::ReadIntoBinding { .. } => {
                self.execute_call_step(step)
            }
            _ => self.execute_binding_step(step),
        }
    }

    // ====== execute_binding_step ====== //
    fn execute_binding_step(&mut self, step: &Step) -> ExecutionResult<()> {
        match &step.kind {
            StepKind::DeclareBinding { binding, source } => {
                let value = self.take_temporary(*source)?;
                self.declare_binding(*binding, value)
            }
            StepKind::StoreBinding { binding, source } => {
                let value = self.take_temporary(*source)?;
                self.write_binding(*binding, value)
            }
            StepKind::IncrementBinding { binding } => self.execute_increment(*binding),
            StepKind::Discard { source } => self.take_temporary(*source).map(drop),
            StepKind::Copy { target, source } => {
                let value = self.take_temporary(*source)?;
                self.store_temporary(*target, value)
            }
            StepKind::MoveBinding { .. } | StepKind::BorrowBinding { .. } => {
                self.execute_access_step(step)
            }
            StepKind::LoadField { .. }
            | StepKind::BorrowField { .. }
            | StepKind::StoreField { .. }
            | StepKind::Construct { .. }
            | StepKind::ConstructArray { .. }
            | StepKind::RepeatArray { .. }
            | StepKind::LoadIndex { .. }
            | StepKind::LoadFieldOf { .. }
            | StepKind::StorePath { .. } => self.execute_field_step(step),
            StepKind::EnterScope => self.enter_scope(),
            StepKind::LeaveScope => self.leave_scope(),
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }

    // ====== execute_increment ====== //
    fn execute_increment(&mut self, binding: usize) -> ExecutionResult<()> {
        let Value::Integer(value) = self.read_binding(binding)? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let result = self.check_integer_result(
            value.checked_add(1),
            self.program.bindings[binding].value_type,
        )?;
        self.write_binding(binding, result)
    }

    // ====== create_constant ====== //
    fn create_constant(
        &mut self,
        constant: &Constant,
        target_type: PrimitiveType,
    ) -> ExecutionResult<Value> {
        match constant {
            Constant::Integer(value) => Ok(Value::Integer(*value)),
            Constant::Float(bits) => match target_type {
                PrimitiveType::Float(FloatKind::F32) => {
                    let value = f64::from_bits(*bits) as f32;
                    Ok(Value::Float32(value.to_bits()))
                }
                PrimitiveType::Float(FloatKind::F64) => Ok(Value::Float64(*bits)),
                _ => Err(self.create_error(RuntimeError::Unsupported)),
            },
            Constant::Char(value) => Ok(Value::Char(*value)),
            Constant::Boolean(value) => Ok(Value::Boolean(*value)),
            Constant::String(text) => self.create_text(text),
        }
    }

    // ====== create_text ====== //
    fn create_text(&mut self, text: &str) -> ExecutionResult<Value> {
        let maximum = self.limits.maximum_text_bytes;
        if text.len() > self.text_budget.remaining_bytes(maximum) {
            return Err(self.create_error(RuntimeError::ResourceLimit));
        }
        let storage = self
            .text_budget
            .store_text(text.to_owned(), maximum)
            .ok_or_else(|| self.create_error(RuntimeError::ResourceLimit))?;
        Ok(Value::Text(storage))
    }

    // ====== take_temporary ====== //
    pub fn take_temporary(&mut self, temporary: TemporaryId) -> ExecutionResult<Value> {
        let value = self
            .frames
            .last_mut()
            .and_then(|frame| frame.temporaries.get_mut(temporary))
            .and_then(Option::take);
        value.ok_or_else(|| self.create_error(RuntimeError::Unsupported))
    }

    // ====== store_temporary ====== //
    pub fn store_temporary(&mut self, temporary: TemporaryId, value: Value) -> ExecutionResult<()> {
        let slot = self
            .frames
            .last_mut()
            .and_then(|frame| frame.temporaries.get_mut(temporary));
        match slot {
            Some(slot) => {
                *slot = Some(value);
                Ok(())
            }
            None => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }

    // ====== read_temporary_type ====== //
    pub fn read_temporary_type(&self, temporary: TemporaryId) -> ExecutionResult<PrimitiveType> {
        self.read_graph()
            .temporaries
            .get(temporary)
            .copied()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))
    }
}

impl Machine<'_> {
    // ====== execute_access_step ====== //
    fn execute_access_step(&mut self, step: &Step) -> ExecutionResult<()> {
        let (target, value) = match &step.kind {
            StepKind::MoveBinding { target, binding } => (*target, self.take_binding(*binding)?),
            StepKind::BorrowBinding {
                target, binding, ..
            } => (*target, self.read_binding(*binding)?),
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        };
        self.store_temporary(target, value)
    }
}
