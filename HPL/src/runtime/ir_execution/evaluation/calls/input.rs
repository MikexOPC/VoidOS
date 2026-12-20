use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::{ExpressionKind, PrimitiveType};
use crate::runtime::input_output::InputRequest;
use crate::runtime::ir_execution::{bindings::resolve_destination, state::Machine};
use crate::runtime::{ExecutionResult, value::Value};

impl Machine<'_> {
    // ====== execute_getline ====== //
    pub fn execute_getline(&mut self) -> ExecutionResult<()> {
        let value = InputRequest {
            channel: self.channel,
            text_budget: &self.text_budget,
            limits: self.limits,
            span: self.current_span,
        }
        .read_input_value(PrimitiveType::String)?;
        self.push_value(value)
    }

    // ====== execute_input_destination ====== //
    pub fn execute_input_destination(&mut self, arguments: &[usize]) -> ExecutionResult<()> {
        let identifier = self.read_input_destination(arguments)?;
        let metadata = &self.program.bindings[identifier];
        if metadata.is_constant {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        if self.values.len() >= self.limits.maximum_values {
            return Err(self.create_error(RuntimeError::ResourceLimit));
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
        let value = request.read_input_value(metadata.value_type)?;
        *binding = value;
        self.values.push(Value::Void);
        Ok(())
    }
    // ====== read_input_destination ====== //
    fn read_input_destination(&self, arguments: &[usize]) -> ExecutionResult<usize> {
        let [argument] = arguments else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let ExpressionKind::InputDestination(identifier) = self.program.expressions[*argument].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        Ok(identifier)
    }
}

#[cfg(test)]
mod input_tests;
