use crate::diagnostics::{Diagnostic, ErrorKind, RuntimeError, Span};
use crate::intermediate_representation::PrimitiveType;
pub(super) use crate::runtime::input_output::InputRequest;
use crate::runtime::{ExecutionResult, state::Machine};
use crate::semantic_analysis::ExpressionType;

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
}

// ====== classify_input_type ====== //
pub(super) fn classify_input_type(
    kind: ExpressionType,
    span: Span,
) -> ExecutionResult<PrimitiveType> {
    match kind {
        ExpressionType::Integer(kind) => Ok(PrimitiveType::Integer(kind)),
        ExpressionType::String => Ok(PrimitiveType::String),
        _ => Err(Diagnostic::new(
            ErrorKind::Runtime(RuntimeError::Unsupported),
            span,
        )),
    }
}
