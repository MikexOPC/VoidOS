use super::bindings::resolve_destination;
use super::machine::Machine;
use crate::diagnostics::{Diagnostic, ErrorKind, RuntimeError};
use crate::integer_kind::IntegerKind;
use crate::intermediate_representation::control_flow::{Step, StepKind, TemporaryId};
use crate::intermediate_representation::{
    BuiltinFunction, CallTarget, ExpressionId, PrimitiveType,
};
use crate::runtime::array::execute_list_operation;
use crate::runtime::buffer::execute_buffer_operation;
use crate::runtime::input_output::{InputRequest, OutputRequest};
use crate::runtime::{
    ExecutionResult,
    value::{Value, convert_float_to_integer, convert_value_to_float, execute_std_string_builtin},
};
use crate::standard_library::parse_integer_text;

impl Machine<'_> {
    // ====== execute_call_step ====== //
    pub fn execute_call_step(&mut self, step: &Step) -> ExecutionResult<()> {
        match &step.kind {
            StepKind::Call {
                target,
                callee,
                arguments,
                origin,
            } => {
                let values = self.take_arguments(arguments)?;
                self.execute_call((*target, *callee, *origin), values)
            }
            StepKind::ReadIntoBinding { target, binding } => {
                self.execute_input_destination(*binding)?;
                self.store_temporary(*target, Value::Void)
            }
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }

    // ====== take_arguments ====== //
    fn take_arguments(&mut self, arguments: &[TemporaryId]) -> ExecutionResult<Vec<Value>> {
        arguments
            .iter()
            .map(|&argument| self.take_temporary(argument))
            .collect()
    }

    // ====== execute_call ====== //
    fn execute_call(
        &mut self,
        call: (TemporaryId, CallTarget, ExpressionId),
        arguments: Vec<Value>,
    ) -> ExecutionResult<()> {
        let (target, callee, origin) = call;
        let result = match callee {
            CallTarget::Function(function) => {
                return self.invoke_function(function, (arguments, Some(target)));
            }
            CallTarget::Builtin(BuiltinFunction::Print) => {
                self.execute_print(origin, &arguments)?;
                Value::Void
            }
            CallTarget::Builtin(BuiltinFunction::ReadLine) => self.execute_getline()?,
            CallTarget::Builtin(builtin) if builtin.is_buffer_operation() => {
                self.execute_buffer_call(builtin, &arguments)?
            }
            CallTarget::Builtin(builtin) if builtin.is_list_operation() => {
                let budget = (&self.array_budget, self.limits.maximum_array_elements);
                execute_list_operation(builtin, &arguments, budget)
                    .map_err(|error| self.create_error(error))?
            }
            CallTarget::Builtin(builtin) => self.execute_conversion(builtin, &arguments)?,
        };
        self.store_temporary(target, result)
    }

    // ====== execute_print ====== //
    fn execute_print(&mut self, origin: ExpressionId, arguments: &[Value]) -> ExecutionResult<()> {
        let parts = self
            .prepared
            .formats
            .get(&origin)
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        OutputRequest {
            channel: self.channel,
            output: &mut self.output,
            maximum_bytes: self.limits.maximum_output_bytes,
            span: self.current_span,
        }
        .write_parts(parts, arguments)
    }

    // ====== execute_getline ====== //
    fn execute_getline(&mut self) -> ExecutionResult<Value> {
        InputRequest {
            channel: self.channel,
            text_budget: &self.text_budget,
            limits: self.limits,
            span: self.current_span,
        }
        .read_input_value(PrimitiveType::String)
    }

    // ====== execute_input_destination ====== //
    fn execute_input_destination(&mut self, identifier: usize) -> ExecutionResult<()> {
        let metadata = &self.program.bindings[identifier];
        if metadata.is_constant {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        let error = self.create_error(RuntimeError::UninitializedVariable);
        let mut request = InputRequest {
            channel: self.channel,
            text_budget: &self.text_budget,
            limits: self.limits,
            span: self.current_span,
        };
        let binding = resolve_destination(
            &mut self.frames,
            &mut self.globals,
            (identifier, metadata.owner),
        )
        .ok_or(error)?;
        *binding = request.read_input_value(metadata.value_type)?;
        Ok(())
    }

    // ====== execute_conversion ====== //
    fn execute_conversion(
        &mut self,
        builtin: BuiltinFunction,
        arguments: &[Value],
    ) -> ExecutionResult<Value> {
        match (builtin, arguments) {
            (BuiltinFunction::ConvertInteger(kind), [Value::Integer(value)]) => {
                self.check_integer_result(Some(*value), PrimitiveType::Integer(kind))
            }
            (BuiltinFunction::ConvertInteger(kind), [Value::Float32(bits)]) => {
                convert_float_to_integer(f64::from(f32::from_bits(*bits)), kind)
                    .map(Value::Integer)
                    .ok_or_else(|| self.create_error(RuntimeError::Overflow))
            }
            (BuiltinFunction::ConvertInteger(kind), [Value::Float64(bits)]) => {
                convert_float_to_integer(f64::from_bits(*bits), kind)
                    .map(Value::Integer)
                    .ok_or_else(|| self.create_error(RuntimeError::Overflow))
            }
            (BuiltinFunction::ConvertInteger(IntegerKind::U32), [Value::Char(character)]) => {
                Ok(Value::Integer(i128::from(u32::from(*character))))
            }
            (BuiltinFunction::ConvertFloat(kind), [argument]) => {
                convert_value_to_float(argument, kind)
                    .ok_or_else(|| self.create_error(RuntimeError::Unsupported))
            }
            (BuiltinFunction::ParseInteger(kind), [Value::Text(storage)]) => {
                parse_integer_text(&storage.text, kind)
                    .map(Value::Integer)
                    .map_err(|error| {
                        Diagnostic::new(ErrorKind::IntegerText(error), self.current_span)
                    })
            }
            (builtin, arguments) if builtin.is_std_operation() => execute_std_string_builtin(
                builtin,
                arguments,
                &self.text_budget,
                self.limits.maximum_text_bytes,
            )
            .map_err(|error| self.create_error(error)),
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }
}

impl Machine<'_> {
    // ====== execute_buffer_call ====== //
    fn execute_buffer_call(
        &mut self,
        operation: BuiltinFunction,
        arguments: &[Value],
    ) -> ExecutionResult<Value> {
        let budget = (&self.buffer_budget, self.limits.maximum_buffer_bytes);
        execute_buffer_operation(operation, arguments, budget)
            .map_err(|error| self.create_error(error))
    }
}
