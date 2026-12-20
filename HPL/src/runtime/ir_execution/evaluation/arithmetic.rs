use super::super::state::Machine;
use crate::diagnostics::RuntimeError;
use crate::integer_arithmetic::{add_checked, divide_checked, multiply_checked, subtract_checked};
use crate::intermediate_representation::{BinaryOperator, ExpressionKind, PrimitiveType};
use crate::runtime::{
    ExecutionResult,
    value::{Value, calculate_bitwise_or_shift, calculate_float_binary, compare_runtime_values},
};

impl Machine<'_> {
    // ====== execute_binary ====== //
    pub fn execute_binary(&mut self, identifier: usize) -> ExecutionResult<()> {
        let right = self.pop_value()?;
        let left = self.pop_value()?;
        let ExpressionKind::Binary { operator, .. } = self.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if matches!(
            operator,
            BinaryOperator::CheckedAdd
                | BinaryOperator::CheckedSubtract
                | BinaryOperator::CheckedMultiply
                | BinaryOperator::CheckedDivide
        ) {
            if let Some(value) = calculate_float_binary(operator, &left, &right) {
                return self.push_value(value);
            }
            return self.execute_integer_binary(identifier, operator, (left, right));
        }
        if matches!(
            operator,
            BinaryOperator::CheckedRemainder
                | BinaryOperator::BitwiseAnd
                | BinaryOperator::BitwiseXor
                | BinaryOperator::BitwiseOr
                | BinaryOperator::CheckedShiftLeft
                | BinaryOperator::CheckedShiftRight
        ) {
            let (Value::Integer(a), Value::Integer(b)) = (left, right) else {
                return Err(self.create_error(RuntimeError::Unsupported));
            };
            let PrimitiveType::Integer(kind) = self.program.expressions[identifier].value_type
            else {
                return Err(self.create_error(RuntimeError::Unsupported));
            };
            let result = calculate_bitwise_or_shift(operator, a, b, kind)
                .map_err(|error| self.create_error(error))?;
            return self.push_value(Value::Integer(result));
        }
        let value = compare_runtime_values(operator, &left, &right)
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        self.push_value(Value::Boolean(value))
    }

    // ====== execute_integer_binary ====== //
    fn execute_integer_binary(
        &mut self,
        identifier: usize,
        operator: BinaryOperator,
        operands: (Value, Value),
    ) -> ExecutionResult<()> {
        let (Value::Integer(left), Value::Integer(right)) = operands else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if operator == BinaryOperator::CheckedDivide && right == 0 {
            return Err(self.create_error(RuntimeError::DivisionByZero));
        }
        let result = self.check_integer_result(
            calculate_integer(operator, left, right),
            self.program.expressions[identifier].value_type,
        )?;
        self.push_value(result)
    }

    // ====== check_integer_result ====== //
    pub fn check_integer_result(
        &self,
        value: Option<i128>,
        kind: PrimitiveType,
    ) -> ExecutionResult<Value> {
        let value = value.ok_or_else(|| self.create_error(RuntimeError::Overflow))?;
        let PrimitiveType::Integer(kind) = kind else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if !kind.contains(value) {
            return Err(self.create_error(RuntimeError::Overflow));
        }
        Ok(Value::Integer(value))
    }
}

// ====== calculate_integer ====== //
fn calculate_integer(operator: BinaryOperator, left: i128, right: i128) -> Option<i128> {
    match operator {
        BinaryOperator::CheckedAdd => add_checked(left, right),
        BinaryOperator::CheckedSubtract => subtract_checked(left, right),
        BinaryOperator::CheckedMultiply => multiply_checked(left, right),
        BinaryOperator::CheckedDivide => divide_checked(left, right),
        _ => None,
    }
}
