use crate::diagnostics::{Diagnostic, ErrorKind, RuntimeError};
use crate::runtime::{ExecutionResult, state::Machine, value::Value};
use crate::semantic_analysis::ExpressionType;
use crate::standard_library::parse_integer_text;

impl Machine<'_> {
    // ====== execute_text_parser ====== //
    pub fn execute_text_parser(
        &mut self,
        destination: ExpressionType,
        arguments: &[Value],
    ) -> ExecutionResult<()> {
        let ([Value::Text(storage)], Some(kind)) = (arguments, destination.read_integer_kind())
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let integer = parse_integer_text(&storage.text, kind)
            .map_err(|error| Diagnostic::new(ErrorKind::IntegerText(error), self.current_span))?;
        self.push_value(Value::Integer(integer))
    }
}
