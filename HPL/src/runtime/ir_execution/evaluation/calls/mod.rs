mod buffers;
mod conversions;
mod input;
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::{BuiltinFunction, CallTarget, ExpressionKind};
use crate::runtime::array::execute_list_operation;
use crate::runtime::ir_execution::state::Machine;
use crate::runtime::{ExecutionResult, value::Value};

impl Machine<'_> {
    // ====== execute_call ====== //
    pub fn execute_call(&mut self, identifier: usize) -> ExecutionResult<()> {
        let ExpressionKind::Call { target, arguments } = &self.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if *target == CallTarget::Builtin(BuiltinFunction::ReadInto) {
            return self.execute_input_destination(arguments);
        }
        let base = self
            .values
            .len()
            .checked_sub(arguments.len())
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        let arguments = self.values.split_off(base);
        match target {
            CallTarget::Function(function) => self.invoke_function(*function, &arguments),
            CallTarget::Builtin(BuiltinFunction::Print) => {
                self.execute_print(identifier, &arguments)?;
                self.push_value(Value::Void)
            }
            CallTarget::Builtin(BuiltinFunction::ReadLine) => self.execute_getline(),
            CallTarget::Builtin(builtin) if builtin.is_buffer_operation() => {
                self.execute_buffer_call(*builtin, &arguments)
            }
            CallTarget::Builtin(builtin) if builtin.is_list_operation() => {
                let budget = (&self.array_budget, self.limits.maximum_array_elements);
                let value = execute_list_operation(*builtin, &arguments, budget)
                    .map_err(|error| self.create_error(error))?;
                self.push_value(value)
            }
            CallTarget::Builtin(builtin) => self.execute_conversion(*builtin, &arguments),
        }
    }
}
