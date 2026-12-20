use crate::abstract_syntax_tree::ExpressionId;
use crate::diagnostics::RuntimeError;
use crate::runtime::input_output::OutputRequest;
use crate::runtime::{ExecutionResult, state::Machine, value::Value};

impl Machine<'_> {
    // ====== execute_print ====== //
    pub fn execute_print(
        &mut self,
        identifier: ExpressionId,
        arguments: &[Value],
    ) -> ExecutionResult<()> {
        let parts = self
            .prepared
            .formats
            .get(&identifier)
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        OutputRequest {
            channel: self.channel,
            output: &mut self.output,
            maximum_bytes: self.limits.maximum_output_bytes,
            span: self.current_span,
        }
        .write_parts(parts, arguments)
    }
}
