use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::diagnostics::RuntimeError;
use crate::runtime::{ExecutionResult, state::Machine, value::Value};
use crate::semantic_analysis::ExpressionType;

impl Machine<'_> {
    // ====== execute_call ====== //
    pub fn execute_call(&mut self, identifier: ExpressionId) -> ExecutionResult<()> {
        let ExpressionKind::Call { name, arguments } =
            &self.analysis.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if name == "getline" {
            return self.execute_input_call(arguments);
        }
        let base = self
            .values
            .len()
            .checked_sub(arguments.len())
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        let arguments = self.values.split_off(base);
        if name == "print" {
            self.execute_print(identifier, &arguments)?;
            return self.push_value(Value::Void);
        }
        self.execute_value_call(name, &arguments)
    }

    // ====== execute_value_call ====== //
    fn execute_value_call(&mut self, name: &str, arguments: &[Value]) -> ExecutionResult<()> {
        if let Some(destination) = ExpressionType::classify_text_parser(name) {
            return self.execute_text_parser(destination, arguments);
        }
        if let Some(destination) = ExpressionType::classify_integer_conversion(name) {
            let [Value::Integer(value)] = arguments else {
                return Err(self.create_error(RuntimeError::Unsupported));
            };
            let result = self.check_integer_result(Some(*value), destination)?;
            return self.push_value(result);
        }
        let index = self
            .prepared
            .functions
            .get(name)
            .copied()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        self.invoke_function(index, arguments)
    }
}
mod input_request;
mod text_parser;
mod typed_input;
