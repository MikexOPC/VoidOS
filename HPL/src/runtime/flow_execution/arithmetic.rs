use super::machine::Machine;
use crate::diagnostics::RuntimeError;
use crate::integer_arithmetic::{add_checked, divide_checked, multiply_checked, subtract_checked};
use crate::intermediate_representation::control_flow::TemporaryId;
use crate::intermediate_representation::{BinaryOperator, PrimitiveType};
use crate::runtime::{
    ExecutionResult,
    value::{
        Value, bitwise_not_integer, calculate_bitwise_or_shift, calculate_float_binary,
        compare_runtime_values, negate_float_value,
    },
};

impl Machine<'_> {
    // ====== execute_negation ====== //
    pub fn execute_negation(
        &mut self,
        target: TemporaryId,
        operand: TemporaryId,
    ) -> ExecutionResult<()> {
        let operand_value = self.take_temporary(operand)?;
        if let Some(negated) = negate_float_value(&operand_value) {
            return self.store_temporary(target, negated);
        }
        let Value::Integer(value) = operand_value else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let result =
            self.check_integer_result(value.checked_neg(), self.read_temporary_type(target)?)?;
        self.store_temporary(target, result)
    }

    // ====== execute_logical_not ====== //
    pub fn execute_logical_not(
        &mut self,
        target: TemporaryId,
        operand: TemporaryId,
    ) -> ExecutionResult<()> {
        let Value::Boolean(flag) = self.take_temporary(operand)? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        self.store_temporary(target, Value::Boolean(!flag))
    }

    // ====== execute_bitwise_not ====== //
    pub fn execute_bitwise_not(
        &mut self,
        target: TemporaryId,
        operand: TemporaryId,
    ) -> ExecutionResult<()> {
        let Value::Integer(value) = self.take_temporary(operand)? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let PrimitiveType::Integer(kind) = self.read_temporary_type(target)? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        self.store_temporary(target, Value::Integer(bitwise_not_integer(value, kind)))
    }

    // ====== execute_binary ====== //
    pub fn execute_binary(
        &mut self,
        target: TemporaryId,
        operator: BinaryOperator,
        operands: (TemporaryId, TemporaryId),
    ) -> ExecutionResult<()> {
        let right = self.take_temporary(operands.1)?;
        let left = self.take_temporary(operands.0)?;
        let result = if is_arithmetic(operator) {
            if let Some(value) = calculate_float_binary(operator, &left, &right) {
                value
            } else {
                self.calculate_integer_result(target, operator, (left, right))?
            }
        } else if matches!(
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
            let PrimitiveType::Integer(kind) = self.read_temporary_type(target)? else {
                return Err(self.create_error(RuntimeError::Unsupported));
            };
            let value = calculate_bitwise_or_shift(operator, a, b, kind)
                .map_err(|error| self.create_error(error))?;
            Value::Integer(value)
        } else {
            let value = compare_runtime_values(operator, &left, &right)
                .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
            Value::Boolean(value)
        };
        self.store_temporary(target, result)
    }

    // ====== calculate_integer_result ====== //
    fn calculate_integer_result(
        &self,
        target: TemporaryId,
        operator: BinaryOperator,
        operands: (Value, Value),
    ) -> ExecutionResult<Value> {
        let (Value::Integer(left), Value::Integer(right)) = operands else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if operator == BinaryOperator::CheckedDivide && right == 0 {
            return Err(self.create_error(RuntimeError::DivisionByZero));
        }
        self.check_integer_result(
            calculate_integer(operator, left, right),
            self.read_temporary_type(target)?,
        )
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

// ====== is_arithmetic ====== //
fn is_arithmetic(operator: BinaryOperator) -> bool {
    matches!(
        operator,
        BinaryOperator::CheckedAdd
            | BinaryOperator::CheckedSubtract
            | BinaryOperator::CheckedMultiply
            | BinaryOperator::CheckedDivide
    )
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
