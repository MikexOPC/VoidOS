use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::diagnostics::RuntimeError;
use crate::integer_arithmetic::{add_checked, divide_checked, multiply_checked, subtract_checked};
use crate::runtime::{ExecutionResult, state::Machine, value::Value};
use crate::semantic_analysis::ExpressionType;

impl Machine<'_> {
    // ====== execute_binary ====== //
    pub fn execute_binary(&mut self, identifier: ExpressionId) -> ExecutionResult<()> {
        let right = self.pop_value()?;
        let left = self.pop_value()?;
        let ExpressionKind::Binary { operator, .. } =
            &self.analysis.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if matches!(operator.as_str(), "+" | "-" | "*" | "/") {
            let (Value::Integer(left), Value::Integer(right)) = (left, right) else {
                return Err(self.create_error(RuntimeError::Unsupported));
            };
            if operator == "/" && right == 0 {
                return Err(self.create_error(RuntimeError::DivisionByZero));
            }
            let result = calculate_integer(operator, left, right);
            let value =
                self.check_integer_result(result, self.analysis.expression_types[identifier])?;
            return self.push_value(value);
        }
        let result = compare_values(operator, (left, right))
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        self.push_value(Value::Boolean(result))
    }

    // ====== check_integer_result ====== //
    pub fn check_integer_result(
        &self,
        value: Option<i128>,
        kind: ExpressionType,
    ) -> ExecutionResult<Value> {
        let value = value.ok_or_else(|| self.create_error(RuntimeError::Overflow))?;
        let Some(kind) = kind.read_integer_kind() else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if !kind.contains(value) {
            return Err(self.create_error(RuntimeError::Overflow));
        }
        Ok(Value::Integer(value))
    }
}

// ====== calculate_integer ====== //
fn calculate_integer(operator: &str, left: i128, right: i128) -> Option<i128> {
    match operator {
        "+" => add_checked(left, right),
        "-" => subtract_checked(left, right),
        "*" => multiply_checked(left, right),
        "/" => divide_checked(left, right),
        _ => None,
    }
}

// ====== compare_values ====== //
fn compare_values(operator: &str, operands: (Value, Value)) -> Option<bool> {
    match (operator, operands) {
        ("==", (left, right)) => Some(left == right),
        ("!=", (left, right)) => Some(left != right),
        (operator, (Value::Integer(left), Value::Integer(right))) => match operator {
            "<" => Some(left < right),
            ">" => Some(left > right),
            "<=" => Some(left <= right),
            ">=" => Some(left >= right),
            _ => None,
        },
        _ => None,
    }
}
