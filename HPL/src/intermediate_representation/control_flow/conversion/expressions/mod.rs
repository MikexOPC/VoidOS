mod operations;
mod short_circuit;
use super::{ConversionResult, Converter};
use crate::diagnostics::{ControlFlowError, Span};
use crate::intermediate_representation::control_flow::{
    BorrowKind, StepKind, TemporaryId, create_error,
};
use crate::intermediate_representation::{
    AccessMode, BinaryOperator, BindingId, BuiltinFunction, CallTarget, Expression, ExpressionId,
    ExpressionKind,
};
use short_circuit::JoinPoint;

enum Work {
    Visit(ExpressionId),
    Emit(ExpressionId),
    ShortCircuit(ExpressionId),
    FinishRight(JoinPoint),
}

impl Converter<'_> {
    // ====== convert_expression ====== //
    pub(super) fn convert_expression(
        &mut self,
        root: ExpressionId,
    ) -> ConversionResult<TemporaryId> {
        let mut work = vec![Work::Visit(root)];
        let mut results: Vec<TemporaryId> = Vec::new();
        while let Some(item) = work.pop() {
            match item {
                Work::Visit(identifier) => {
                    self.visit_expression(identifier, &mut work, &mut results)?
                }
                Work::Emit(identifier) => self.emit_operation(identifier, &mut results)?,
                Work::ShortCircuit(identifier) => {
                    self.branch_short_circuit(identifier, &mut work, &mut results)?
                }
                Work::FinishRight(point) => self.join_short_circuit(point, &mut results)?,
            }
        }
        take_result(&mut results, self.program.expressions[root].span)
    }

    // ====== visit_expression ====== //
    fn visit_expression(
        &mut self,
        identifier: ExpressionId,
        work: &mut Vec<Work>,
        results: &mut Vec<TemporaryId>,
    ) -> ConversionResult<()> {
        let program = self.program;
        let expression = &program.expressions[identifier];
        match &expression.kind {
            ExpressionKind::Constant(_)
            | ExpressionKind::Load(_)
            | ExpressionKind::SharedBorrow(_)
            | ExpressionKind::ExclusiveBorrow(_)
            | ExpressionKind::LoadField { .. }
            | ExpressionKind::SharedFieldBorrow { .. }
            | ExpressionKind::ExclusiveFieldBorrow { .. } => {
                results.push(self.emit_leaf(expression)?);
                Ok(())
            }
            ExpressionKind::Call {
                target: CallTarget::Builtin(BuiltinFunction::ReadInto),
                ..
            } => {
                results.push(self.emit_read_into(expression)?);
                Ok(())
            }
            ExpressionKind::LoadIndex { array, index }
                if matches!(
                    self.program.expressions[*array].kind,
                    ExpressionKind::Load(binding)
                        if matches!(
                            self.program.bindings[binding].value_type,
                            crate::intermediate_representation::PrimitiveType::List(_)
                        )
                ) =>
            {
                let ExpressionKind::Load(binding) = self.program.expressions[*array].kind else {
                    unreachable!();
                };
                let array_expr = &self.program.expressions[*array];
                let target = self.allocate_temporary(array_expr.value_type, array_expr.span)?;
                self.push_step(
                    borrow_step(binding, target, BorrowKind::Shared),
                    array_expr.span,
                )?;
                results.push(target);
                work.push(Work::Emit(identifier));
                work.push(Work::Visit(*index));
                Ok(())
            }
            ExpressionKind::InputDestination(_) => {
                Err(create_error(ControlFlowError::Unsupported, expression.span))
            }
            _ => schedule_operation(identifier, expression, work),
        }
    }

    // ====== create_binding_read ====== //
    fn create_binding_read(&self, binding: BindingId, target: TemporaryId) -> StepKind {
        let metadata = &self.program.bindings[binding];
        match metadata.access {
            AccessMode::Shared => borrow_step(binding, target, BorrowKind::Shared),
            AccessMode::Exclusive => borrow_step(binding, target, BorrowKind::Exclusive),
            AccessMode::Owned if self.program.is_move_type(metadata.value_type) => {
                StepKind::MoveBinding { target, binding }
            }
            AccessMode::Owned => StepKind::LoadBinding { target, binding },
        }
    }

    // ====== emit_leaf ====== //
    fn emit_leaf(&mut self, expression: &Expression) -> ConversionResult<TemporaryId> {
        let span = expression.span;
        let target = self.allocate_temporary(expression.value_type, span)?;
        let kind = match &expression.kind {
            ExpressionKind::Constant(value) => StepKind::LoadConstant {
                target,
                value: value.clone(),
            },
            ExpressionKind::Load(binding) => self.create_binding_read(*binding, target),
            ExpressionKind::SharedBorrow(binding) => {
                borrow_step(*binding, target, BorrowKind::Shared)
            }
            ExpressionKind::ExclusiveBorrow(binding) => {
                borrow_step(*binding, target, BorrowKind::Exclusive)
            }
            ExpressionKind::LoadField { binding, path } => StepKind::LoadField {
                target,
                binding: *binding,
                path: path.clone(),
            },
            ExpressionKind::SharedFieldBorrow { binding, path } => {
                field_borrow_step((*binding, path), target, BorrowKind::Shared)
            }
            ExpressionKind::ExclusiveFieldBorrow { binding, path } => {
                field_borrow_step((*binding, path), target, BorrowKind::Exclusive)
            }
            _ => return Err(create_error(ControlFlowError::InvalidReference, span)),
        };
        self.push_step(kind, span)?;
        Ok(target)
    }
}

// ====== borrow_step ====== //
fn borrow_step(binding: BindingId, target: TemporaryId, kind: BorrowKind) -> StepKind {
    StepKind::BorrowBinding {
        target,
        binding,
        kind,
    }
}

// ====== field_borrow_step ====== //
fn field_borrow_step(
    (binding, path): (BindingId, &[usize]),
    target: TemporaryId,
    kind: BorrowKind,
) -> StepKind {
    StepKind::BorrowField {
        target,
        binding,
        path: path.to_vec(),
        kind,
    }
}

// ====== schedule_operation ====== //
fn schedule_operation(
    identifier: ExpressionId,
    expression: &Expression,
    work: &mut Vec<Work>,
) -> ConversionResult<()> {
    if let ExpressionKind::Binary { operator, left, .. } = &expression.kind
        && is_short_circuit(*operator)
    {
        work.push(Work::ShortCircuit(identifier));
        work.push(Work::Visit(*left));
        return Ok(());
    }
    work.push(Work::Emit(identifier));
    schedule_operands(expression, work)
}

// ====== schedule_operands ====== //
fn schedule_operands(expression: &Expression, work: &mut Vec<Work>) -> ConversionResult<()> {
    match &expression.kind {
        ExpressionKind::CheckedNegate(operand)
        | ExpressionKind::LogicalNot(operand)
        | ExpressionKind::BitwiseNot(operand)
        | ExpressionKind::RepeatArray { value: operand, .. }
        | ExpressionKind::LoadFieldOf {
            object: operand, ..
        } => work.push(Work::Visit(*operand)),
        ExpressionKind::Binary { left, right, .. }
        | ExpressionKind::LoadIndex {
            array: left,
            index: right,
        } => {
            work.push(Work::Visit(*right));
            work.push(Work::Visit(*left));
        }
        ExpressionKind::Call {
            arguments: operands,
            ..
        }
        | ExpressionKind::Construct {
            fields: operands, ..
        }
        | ExpressionKind::ConstructArray(operands) => {
            let arguments = operands;
            let visits = arguments
                .iter()
                .rev()
                .map(|&argument| Work::Visit(argument));
            work.extend(visits);
        }
        _ => {
            let span = expression.span;
            return Err(create_error(ControlFlowError::InvalidReference, span));
        }
    }
    Ok(())
}

// ====== take_result ====== //
fn take_result(results: &mut Vec<TemporaryId>, span: Span) -> ConversionResult<TemporaryId> {
    results
        .pop()
        .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))
}

// ====== is_short_circuit ====== //
fn is_short_circuit(operator: BinaryOperator) -> bool {
    matches!(
        operator,
        BinaryOperator::ShortCircuitAnd | BinaryOperator::ShortCircuitOr
    )
}
