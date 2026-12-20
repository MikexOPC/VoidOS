use crate::diagnostics::{Diagnostic, ErrorKind, RuntimeError, Span};
use crate::intermediate_representation::PrimitiveType;
use crate::runtime::text::{TextBudget, TextStorage};
use crate::runtime::{ExecutionResult, InputLimits, RuntimeChannel, RuntimeLimits, value::Value};
use crate::standard_library::parse_integer_text;
use std::rc::Rc;

pub(in crate::runtime) struct InputRequest<'channel> {
    pub channel: &'channel mut dyn RuntimeChannel,
    pub text_budget: &'channel TextBudget,
    pub limits: RuntimeLimits,
    pub span: Span,
}

impl InputRequest<'_> {
    // ====== read_input_storage ====== //
    fn read_input_storage(&mut self) -> ExecutionResult<Rc<TextStorage>> {
        let text = self
            .channel
            .read_line(InputLimits {
                maximum_line_bytes: self.limits.maximum_input_line_bytes,
                maximum_text_bytes: self
                    .text_budget
                    .remaining_bytes(self.limits.maximum_text_bytes),
            })
            .map_err(|kind| Diagnostic::new(kind, self.span))?;
        self.text_budget
            .store_text(text, self.limits.maximum_text_bytes)
            .ok_or_else(|| {
                Diagnostic::new(ErrorKind::Runtime(RuntimeError::ResourceLimit), self.span)
            })
    }

    // ====== read_input_value ====== //
    pub fn read_input_value(&mut self, destination: PrimitiveType) -> ExecutionResult<Value> {
        let storage = self.read_input_storage()?;
        if destination == PrimitiveType::String {
            return Ok(Value::Text(storage));
        }
        let PrimitiveType::Integer(kind) = destination else {
            return Err(Diagnostic::new(
                ErrorKind::Runtime(RuntimeError::Unsupported),
                self.span,
            ));
        };
        parse_integer_text(&storage.text, kind)
            .map(Value::Integer)
            .map_err(|error| Diagnostic::new(ErrorKind::IntegerText(error), self.span))
    }
}
