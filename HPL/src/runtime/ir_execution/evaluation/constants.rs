use super::super::state::Machine;
use crate::diagnostics::RuntimeError;
use crate::integer_kind::FloatKind;
use crate::intermediate_representation::{Constant, PrimitiveType};
use crate::runtime::{ExecutionResult, value::Value};

impl Machine<'_> {
    // ====== evaluate_constant ====== //
    pub fn evaluate_constant(
        &mut self,
        constant: &Constant,
        value_type: PrimitiveType,
    ) -> ExecutionResult<()> {
        match constant {
            Constant::Integer(value) => self.push_value(Value::Integer(*value)),
            Constant::Float(bits) => match value_type {
                PrimitiveType::Float(FloatKind::F32) => {
                    let value = f64::from_bits(*bits) as f32;
                    self.push_value(Value::Float32(value.to_bits()))
                }
                PrimitiveType::Float(FloatKind::F64) => self.push_value(Value::Float64(*bits)),
                _ => Err(self.create_error(RuntimeError::Unsupported)),
            },
            Constant::Char(value) => self.push_value(Value::Char(*value)),
            Constant::Boolean(value) => self.push_value(Value::Boolean(*value)),
            Constant::String(text) => self.evaluate_text(text),
        }
    }

    // ====== evaluate_text ====== //
    fn evaluate_text(&mut self, text: &str) -> ExecutionResult<()> {
        if text.len()
            > self
                .text_budget
                .remaining_bytes(self.limits.maximum_text_bytes)
        {
            return Err(self.create_error(RuntimeError::ResourceLimit));
        }
        let storage = self
            .text_budget
            .store_text(text.to_owned(), self.limits.maximum_text_bytes)
            .ok_or_else(|| self.create_error(RuntimeError::ResourceLimit))?;
        self.push_value(Value::Text(storage))
    }
}
