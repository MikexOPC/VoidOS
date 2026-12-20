use crate::diagnostics::{Diagnostic, ErrorKind, RuntimeError};
use crate::runtime::{ExecutionResult, state::Machine, value::Value};
use crate::standard_library::decode_string;

impl Machine<'_> {
    // ====== evaluate_text ====== //
    pub fn evaluate_text(&mut self, raw: &str) -> ExecutionResult<()> {
        let length = measure_literal(raw);
        if length
            > self
                .text_budget
                .remaining_bytes(self.limits.maximum_text_bytes)
        {
            return Err(self.create_error(RuntimeError::ResourceLimit));
        }
        let text = decode_string(raw)
            .map_err(|error| Diagnostic::new(ErrorKind::Output(error), self.current_span))?;
        self.push_text(text)
    }

    // ====== push_text ====== //
    fn push_text(&mut self, text: String) -> ExecutionResult<()> {
        let storage = self
            .text_budget
            .store_text(text, self.limits.maximum_text_bytes)
            .ok_or_else(|| self.create_error(RuntimeError::ResourceLimit))?;
        self.push_value(Value::Text(storage))
    }
}

// ====== measure_literal ====== //
fn measure_literal(raw: &str) -> usize {
    let mut bytes = raw
        .as_bytes()
        .iter()
        .skip(1)
        .take(raw.len().saturating_sub(2));
    let mut length: usize = 0;
    while let Some(&byte) = bytes.next() {
        length = length.saturating_add(1);
        if byte == b'\\' {
            bytes.next();
        }
    }
    length
}
