use super::{ConversionResult, Converter, take_result};
use crate::diagnostics::{ControlFlowError, Span};
use crate::intermediate_representation::control_flow::{StepKind, TemporaryId, create_error};
use crate::intermediate_representation::{
    BinaryOperator, Expression, ExpressionId, ExpressionKind,
};

impl Converter<'_> {
    // ====== emit_operation ====== //
    pub(super) fn emit_operation(
        &mut self,
        identifier: ExpressionId,
        results: &mut Vec<TemporaryId>,
    ) -> ConversionResult<()> {
        let program = self.program;
        let expression = &program.expressions[identifier];
        let span = expression.span;
        let target = self.allocate_temporary(expression.value_type, span)?;
        let kind = create_operation_step((identifier, expression), target, results)?;
        self.push_step(kind, span)?;
        results.push(target);
        Ok(())
    }
}

// ====== create_operation_step ====== //
fn create_operation_step(
    (identifier, expression): (ExpressionId, &Expression),
    target: TemporaryId,
    results: &mut Vec<TemporaryId>,
) -> ConversionResult<StepKind> {
    let span = expression.span;
    match &expression.kind {
        ExpressionKind::CheckedNegate(_) => {
            let operand = take_result(results, span)?;
            Ok(StepKind::CheckedNegate { target, operand })
        }
        ExpressionKind::LogicalNot(_) => {
            let operand = take_result(results, span)?;
            Ok(StepKind::LogicalNot { target, operand })
        }
        ExpressionKind::BitwiseNot(_) => {
            let operand = take_result(results, span)?;
            Ok(StepKind::BitwiseNot { target, operand })
        }
        ExpressionKind::Binary { operator, .. } => {
            create_binary_step(*operator, target, results, span)
        }
        ExpressionKind::Call {
            target: callee,
            arguments,
        } => Ok(StepKind::Call {
            target,
            callee: *callee,
            arguments: take_arguments(results, arguments.len(), span)?,
            origin: identifier,
        }),
        ExpressionKind::Construct { struct_id, fields } => Ok(StepKind::Construct {
            target,
            struct_id: *struct_id,
            fields: take_arguments(results, fields.len(), span)?,
        }),
        ExpressionKind::ConstructArray(elements) => Ok(StepKind::ConstructArray {
            target,
            elements: take_arguments(results, elements.len(), span)?,
        }),
        ExpressionKind::RepeatArray { count, .. } => Ok(StepKind::RepeatArray {
            target,
            value: take_result(results, span)?,
            count: *count,
        }),
        ExpressionKind::LoadIndex { .. } => {
            let index = take_result(results, span)?;
            let array = take_result(results, span)?;
            Ok(StepKind::LoadIndex {
                target,
                array,
                index,
            })
        }
        ExpressionKind::LoadFieldOf { field, .. } => Ok(StepKind::LoadFieldOf {
            target,
            object: take_result(results, span)?,
            field: *field,
        }),
        _ => Err(create_error(ControlFlowError::InvalidReference, span)),
    }
}

// ====== create_binary_step ====== //
fn create_binary_step(
    operator: BinaryOperator,
    target: TemporaryId,
    results: &mut Vec<TemporaryId>,
    span: Span,
) -> ConversionResult<StepKind> {
    let right = take_result(results, span)?;
    let left = take_result(results, span)?;
    Ok(StepKind::Binary {
        target,
        operator,
        left,
        right,
    })
}

// ====== take_arguments ====== //
fn take_arguments(
    results: &mut Vec<TemporaryId>,
    count: usize,
    span: Span,
) -> ConversionResult<Vec<TemporaryId>> {
    let start = results
        .len()
        .checked_sub(count)
        .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))?;
    Ok(results.split_off(start))
}

impl Converter<'_> {
    // ====== emit_read_into ====== //
    pub(super) fn emit_read_into(
        &mut self,
        expression: &Expression,
    ) -> ConversionResult<TemporaryId> {
        let span = expression.span;
        let ExpressionKind::Call { arguments, .. } = &expression.kind else {
            return Err(create_error(ControlFlowError::InvalidReference, span));
        };
        let [argument] = arguments.as_slice() else {
            return Err(create_error(ControlFlowError::Unsupported, span));
        };
        let ExpressionKind::InputDestination(binding) = &self.program.expressions[*argument].kind
        else {
            return Err(create_error(ControlFlowError::Unsupported, span));
        };
        let binding = *binding;
        let target = self.allocate_temporary(expression.value_type, span)?;
        self.push_step(StepKind::ReadIntoBinding { target, binding }, span)?;
        Ok(target)
    }
}
