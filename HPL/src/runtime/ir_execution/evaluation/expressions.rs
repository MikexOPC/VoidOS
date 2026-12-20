use super::super::{state::Machine, task::Task};
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::{BinaryOperator, ExpressionKind, PrimitiveType};
use crate::runtime::{
    ExecutionResult,
    value::{Value, bitwise_not_integer, negate_float_value},
};

impl Machine<'_> {
    // ====== evaluate_expression ====== //
    pub fn evaluate_expression(&mut self, identifier: usize) -> ExecutionResult<()> {
        match &self.program.expressions[identifier].kind {
            ExpressionKind::Constant(constant) => {
                let value_type = self.program.expressions[identifier].value_type;
                self.evaluate_constant(constant, value_type)
            }
            ExpressionKind::Load(binding) => {
                let value = self.use_binding(*binding)?;
                self.push_value(value)
            }
            ExpressionKind::SharedBorrow(binding) | ExpressionKind::ExclusiveBorrow(binding) => {
                let value = self.read_binding(*binding)?;
                self.push_value(value)
            }
            ExpressionKind::InputDestination(_) => {
                Err(self.create_error(RuntimeError::Unsupported))
            }
            ExpressionKind::LoadField { .. }
            | ExpressionKind::SharedFieldBorrow { .. }
            | ExpressionKind::ExclusiveFieldBorrow { .. }
            | ExpressionKind::Construct { .. }
            | ExpressionKind::ConstructArray(_)
            | ExpressionKind::RepeatArray { .. }
            | ExpressionKind::LoadIndex { .. }
            | ExpressionKind::LoadFieldOf { .. } => self.evaluate_struct_expression(identifier),
            ExpressionKind::CheckedNegate(child) => {
                self.push_task(Task::Negate(identifier))?;
                self.push_task(Task::Evaluate(*child))
            }
            ExpressionKind::LogicalNot(child) => {
                self.push_task(Task::LogicalNot(identifier))?;
                self.push_task(Task::Evaluate(*child))
            }
            ExpressionKind::BitwiseNot(child) => {
                self.push_task(Task::BitwiseNot(identifier))?;
                self.push_task(Task::Evaluate(*child))
            }
            ExpressionKind::Binary {
                operator,
                left,
                right,
            } => self.schedule_binary(identifier, *operator, (*left, *right)),
            ExpressionKind::Call { arguments, .. } => self.schedule_call(identifier, arguments),
        }
    }

    // ====== schedule_call ====== //
    fn schedule_call(&mut self, identifier: usize, arguments: &[usize]) -> ExecutionResult<()> {
        self.push_task(Task::Call(identifier))?;
        for &argument in arguments.iter().rev() {
            if !matches!(
                self.program.expressions[argument].kind,
                ExpressionKind::InputDestination(_)
            ) {
                self.push_task(Task::Evaluate(argument))?;
            }
        }
        Ok(())
    }

    // ====== schedule_binary ====== //
    fn schedule_binary(
        &mut self,
        identifier: usize,
        operator: BinaryOperator,
        operands: (usize, usize),
    ) -> ExecutionResult<()> {
        if matches!(
            operator,
            BinaryOperator::ShortCircuitAnd | BinaryOperator::ShortCircuitOr
        ) {
            self.push_task(Task::Logical(identifier))?;
        } else {
            self.push_task(Task::Binary(identifier))?;
            self.push_task(Task::Evaluate(operands.1))?;
        }
        self.push_task(Task::Evaluate(operands.0))
    }

    // ====== execute_logical ====== //
    pub fn execute_logical(&mut self, identifier: usize) -> ExecutionResult<()> {
        let Value::Boolean(left) = self.pop_value()? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let ExpressionKind::Binary {
            operator, right, ..
        } = self.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if (operator == BinaryOperator::ShortCircuitAnd && !left)
            || (operator == BinaryOperator::ShortCircuitOr && left)
        {
            return self.push_value(Value::Boolean(left));
        }
        self.push_task(Task::Evaluate(right))
    }

    // ====== execute_negation ====== //
    pub fn execute_negation(&mut self, identifier: usize) -> ExecutionResult<()> {
        let operand = self.pop_value()?;
        if let Some(negated) = negate_float_value(&operand) {
            return self.push_value(negated);
        }
        let Value::Integer(value) = operand else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let result = self.check_integer_result(
            value.checked_neg(),
            self.program.expressions[identifier].value_type,
        )?;
        self.push_value(result)
    }

    // ====== execute_logical_not ====== //
    pub fn execute_logical_not(&mut self) -> ExecutionResult<()> {
        let Value::Boolean(flag) = self.pop_value()? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        self.push_value(Value::Boolean(!flag))
    }

    // ====== execute_bitwise_not ====== //
    pub fn execute_bitwise_not(&mut self, identifier: usize) -> ExecutionResult<()> {
        let Value::Integer(value) = self.pop_value()? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let PrimitiveType::Integer(kind) = self.program.expressions[identifier].value_type else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        self.push_value(Value::Integer(bitwise_not_integer(value, kind)))
    }
}
