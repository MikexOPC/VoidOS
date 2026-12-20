use crate::intermediate_representation::BuiltinFunction;
use crate::runtime::buffer::execute_buffer_operation;
use crate::runtime::ir_execution::state::Machine;
use crate::runtime::{ExecutionResult, value::Value};

impl Machine<'_> {
    // ====== execute_buffer_call ====== //
    pub fn execute_buffer_call(
        &mut self,
        operation: BuiltinFunction,
        arguments: &[Value],
    ) -> ExecutionResult<()> {
        let budget = (&self.buffer_budget, self.limits.maximum_buffer_bytes);
        let value = execute_buffer_operation(operation, arguments, budget)
            .map_err(|error| self.create_error(error))?;
        self.push_value(value)
    }
}
