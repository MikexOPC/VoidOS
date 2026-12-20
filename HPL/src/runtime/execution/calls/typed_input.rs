use super::input_request::{InputRequest, classify_input_type};
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::diagnostics::{Diagnostic, ErrorKind, RuntimeError, Span};
use crate::runtime::ExecutionResult;
use crate::runtime::frames::{Binding, Frame};
use crate::runtime::{state::Machine, value::Value};
use std::collections::BTreeMap;

impl Machine<'_> {
    // ====== execute_input_call ====== //
    pub fn execute_input_call(&mut self, arguments: &[ExpressionId]) -> ExecutionResult<()> {
        if arguments.is_empty() {
            return self.execute_getline();
        }
        let [argument] = arguments else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let ExpressionKind::MutableAccess(name) =
            &self.analysis.program.expressions[*argument].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        self.execute_getline_into(name)
    }

    // ====== execute_getline_into ====== //
    fn execute_getline_into(&mut self, name: &str) -> ExecutionResult<()> {
        if self.values.len() >= self.limits.maximum_values {
            return Err(self.create_error(RuntimeError::ResourceLimit));
        }
        let mut request = InputRequest {
            channel: self.channel,
            text_budget: &self.text_budget,
            limits: self.limits,
            span: self.current_span,
        };
        let binding =
            resolve_input_binding(&mut self.frames, &mut self.globals, name, self.current_span)?;
        let value =
            request.read_input_value(classify_input_type(binding.value_type, request.span)?)?;
        binding.value = value;
        self.values.push(Value::Void);
        Ok(())
    }
}

// ====== resolve_input_binding ====== //
fn resolve_input_binding<'scope, 'program>(
    frames: &'scope mut [Frame<'program>],
    globals: &'scope mut BTreeMap<&'program str, Binding>,
    name: &str,
    span: Span,
) -> ExecutionResult<&'scope mut Binding> {
    let binding = frames
        .last_mut()
        .and_then(|frame| {
            frame
                .scopes
                .iter_mut()
                .rev()
                .find_map(|scope| scope.get_mut(name))
        })
        .or_else(|| globals.get_mut(name))
        .ok_or_else(|| {
            Diagnostic::new(
                ErrorKind::Runtime(RuntimeError::UninitializedVariable),
                span,
            )
        })?;
    if binding.is_constant {
        return Err(Diagnostic::new(
            ErrorKind::Runtime(RuntimeError::Unsupported),
            span,
        ));
    }
    Ok(binding)
}

#[cfg(test)]
#[path = "typed_input_tests/mod.rs"]
mod tests;
