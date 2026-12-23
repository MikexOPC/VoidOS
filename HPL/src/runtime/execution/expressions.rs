use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::diagnostics::RuntimeError;
use crate::runtime::{ExecutionResult, state::Machine, task::Task, value::Value};

impl Machine<'_> {
    // ====== evaluate_expression ====== //
    pub fn evaluate_expression(&mut self, identifier: ExpressionId) -> ExecutionResult<()> {
        match &self.analysis.program.expressions[identifier].kind {
            ExpressionKind::Integer(text) => {
                let value = text
                    .parse::<i128>()
                    .map_err(|_| self.create_error(RuntimeError::Overflow))?;
                self.push_value(Value::Integer(value))
            }
            ExpressionKind::Boolean(value) => self.push_value(Value::Boolean(*value)),
            ExpressionKind::RawString(raw) => self.evaluate_text(raw),
            ExpressionKind::Name(name) => self.push_value(self.read_binding(name)?.value),
            ExpressionKind::MutableAccess(_)
            | ExpressionKind::SharedAccess(_)
            | ExpressionKind::FieldAccess { .. }
            | ExpressionKind::MutableFieldAccess { .. }
            | ExpressionKind::SharedFieldAccess { .. }
            | ExpressionKind::ArrayLiteral(_)
            | ExpressionKind::ArrayRepeat { .. }
            | ExpressionKind::IndexAccess { .. }
            | ExpressionKind::Float(_)
            | ExpressionKind::Char(_)
            | ExpressionKind::BitwiseNot(_) => Err(self.create_error(RuntimeError::Unsupported)),
            ExpressionKind::LogicalNot(child) => {
                self.push_task(Task::Negate(identifier))?;
                self.push_task(Task::Evaluate(*child))
            }
            ExpressionKind::Negate(child) => self.schedule_negation(identifier, *child),
            ExpressionKind::Binary {
                operator,
                left,
                right,
            } => self.schedule_binary(identifier, operator, (*left, *right)),
            ExpressionKind::Call { arguments, .. } => self.schedule_call(identifier, arguments),
        }
    }

    // ====== schedule_call ====== //
    fn schedule_call(
        &mut self,
        identifier: ExpressionId,
        arguments: &[ExpressionId],
    ) -> ExecutionResult<()> {
        self.push_task(Task::Call(identifier))?;
        for &argument in arguments.iter().rev() {
            if !matches!(
                self.analysis.program.expressions[argument].kind,
                ExpressionKind::MutableAccess(_)
            ) {
                self.push_task(Task::Evaluate(argument))?;
            }
        }
        Ok(())
    }

    // ====== schedule_negation ====== //
    fn schedule_negation(
        &mut self,
        identifier: ExpressionId,
        child: ExpressionId,
    ) -> ExecutionResult<()> {
        if let ExpressionKind::Integer(raw) = &self.analysis.program.expressions[child].kind {
            let magnitude = raw
                .parse::<i128>()
                .map_err(|_| self.create_error(RuntimeError::Overflow))?;
            let value = -magnitude;
            let value =
                self.check_integer_result(Some(value), self.analysis.expression_types[identifier])?;
            return self.push_value(value);
        }
        self.push_task(Task::Negate(identifier))?;
        self.push_task(Task::Evaluate(child))
    }

    // ====== schedule_binary ====== //
    fn schedule_binary(
        &mut self,
        identifier: ExpressionId,
        operator: &str,
        operands: (ExpressionId, ExpressionId),
    ) -> ExecutionResult<()> {
        if matches!(operator, "&&" | "||") {
            self.push_task(Task::Logical(identifier))?;
        } else {
            self.push_task(Task::Binary(identifier))?;
            self.push_task(Task::Evaluate(operands.1))?;
        }
        self.push_task(Task::Evaluate(operands.0))
    }

    // ====== execute_logical ====== //
    pub fn execute_logical(&mut self, identifier: ExpressionId) -> ExecutionResult<()> {
        let Value::Boolean(left) = self.pop_value()? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let ExpressionKind::Binary {
            operator, right, ..
        } = &self.analysis.program.expressions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if (operator == "&&" && !left) || (operator == "||" && left) {
            return self.push_value(Value::Boolean(left));
        }
        self.push_task(Task::Evaluate(*right))
    }

    // ====== execute_negation ====== //
    pub fn execute_negation(&mut self, identifier: ExpressionId) -> ExecutionResult<()> {
        if matches!(
            self.analysis.program.expressions[identifier].kind,
            ExpressionKind::LogicalNot(_)
        ) {
            let Value::Boolean(value) = self.pop_value()? else {
                return Err(self.create_error(RuntimeError::Unsupported));
            };
            return self.push_value(Value::Boolean(!value));
        }
        let Value::Integer(value) = self.pop_value()? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let result = self.check_integer_result(
            value.checked_neg(),
            self.analysis.expression_types[identifier],
        )?;
        self.push_value(result)
    }
}
