use crate::diagnostics::{Diagnostic, ErrorKind, RuntimeError};
use crate::integer_kind::IntegerKind;
use crate::intermediate_representation::{BuiltinFunction, PrimitiveType};
use crate::runtime::ir_execution::state::Machine;
use crate::runtime::{
    ExecutionResult,
    value::{Value, convert_float_to_integer, convert_value_to_float, execute_std_string_builtin},
};
use crate::standard_library::parse_integer_text;

impl Machine<'_> {
    // ====== execute_conversion ====== //
    pub fn execute_conversion(
        &mut self,
        builtin: BuiltinFunction,
        arguments: &[Value],
    ) -> ExecutionResult<()> {
        match (builtin, arguments) {
            (BuiltinFunction::ConvertInteger(kind), [Value::Integer(value)]) => {
                let value =
                    self.check_integer_result(Some(*value), PrimitiveType::Integer(kind))?;
                self.push_value(value)
            }
            (BuiltinFunction::ConvertInteger(kind), [Value::Float32(bits)]) => {
                let value = convert_float_to_integer(f64::from(f32::from_bits(*bits)), kind)
                    .ok_or_else(|| self.create_error(RuntimeError::Overflow))?;
                self.push_value(Value::Integer(value))
            }
            (BuiltinFunction::ConvertInteger(kind), [Value::Float64(bits)]) => {
                let value = convert_float_to_integer(f64::from_bits(*bits), kind)
                    .ok_or_else(|| self.create_error(RuntimeError::Overflow))?;
                self.push_value(Value::Integer(value))
            }
            (BuiltinFunction::ConvertInteger(IntegerKind::U32), [Value::Char(character)]) => {
                self.push_value(Value::Integer(i128::from(u32::from(*character))))
            }
            (BuiltinFunction::ConvertFloat(kind), [argument]) => {
                let value = convert_value_to_float(argument, kind)
                    .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
                self.push_value(value)
            }
            (BuiltinFunction::ParseInteger(kind), [Value::Text(storage)]) => {
                let value = parse_integer_text(&storage.text, kind).map_err(|error| {
                    Diagnostic::new(ErrorKind::IntegerText(error), self.current_span)
                })?;
                self.push_value(Value::Integer(value))
            }
            (builtin, arguments) if builtin.is_std_operation() => {
                let value = execute_std_string_builtin(
                    builtin,
                    arguments,
                    &self.text_budget,
                    self.limits.maximum_text_bytes,
                )
                .map_err(|error| self.create_error(error))?;
                self.push_value(value)
            }
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }
}
