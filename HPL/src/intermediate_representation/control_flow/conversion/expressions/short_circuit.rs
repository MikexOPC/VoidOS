use super::{ConversionResult, Converter, Work, take_result};
use crate::diagnostics::{ControlFlowError, Span};
use crate::intermediate_representation::control_flow::{
    BlockId, StepKind, TemporaryId, Terminator, TerminatorKind, create_error,
};
use crate::intermediate_representation::{BinaryOperator, Constant, ExpressionId, ExpressionKind};

struct ShortCircuitBlocks {
    right: BlockId,
    short: BlockId,
    join: BlockId,
}

pub(super) struct JoinPoint {
    result: TemporaryId,
    blocks: ShortCircuitBlocks,
    short_value: bool,
    span: Span,
}

impl Converter<'_> {
    // ====== branch_short_circuit ====== //
    pub(super) fn branch_short_circuit(
        &mut self,
        identifier: ExpressionId,
        work: &mut Vec<Work>,
        results: &mut Vec<TemporaryId>,
    ) -> ConversionResult<()> {
        let program = self.program;
        let expression = &program.expressions[identifier];
        let span = expression.span;
        let ExpressionKind::Binary {
            operator, right, ..
        } = &expression.kind
        else {
            return Err(create_error(ControlFlowError::InvalidReference, span));
        };
        let condition = take_result(results, span)?;
        let result = self.allocate_temporary(expression.value_type, span)?;
        let blocks = self.create_short_circuit_blocks(span)?;
        let is_and = *operator == BinaryOperator::ShortCircuitAnd;
        self.branch_on_left(condition, is_and, &blocks, span)?;
        self.current = blocks.right;
        let point = JoinPoint::create_join_point(result, blocks, !is_and, span);
        work.push(Work::FinishRight(point));
        work.push(Work::Visit(*right));
        Ok(())
    }

    // ====== create_short_circuit_blocks ====== //
    fn create_short_circuit_blocks(&mut self, span: Span) -> ConversionResult<ShortCircuitBlocks> {
        Ok(ShortCircuitBlocks {
            right: self.new_block(span)?,
            short: self.new_block(span)?,
            join: self.new_block(span)?,
        })
    }

    // ====== branch_on_left ====== //
    fn branch_on_left(
        &mut self,
        condition: TemporaryId,
        is_and: bool,
        blocks: &ShortCircuitBlocks,
        span: Span,
    ) -> ConversionResult<()> {
        let (if_true, if_false) = match is_and {
            true => (blocks.right, blocks.short),
            false => (blocks.short, blocks.right),
        };
        let kind = TerminatorKind::Branch {
            condition,
            if_true,
            if_false,
        };
        self.terminate(Terminator { kind, span })
    }

    // ====== join_short_circuit ====== //
    pub(super) fn join_short_circuit(
        &mut self,
        point: JoinPoint,
        results: &mut Vec<TemporaryId>,
    ) -> ConversionResult<()> {
        let span = point.span;
        let source = take_result(results, span)?;
        let target = point.result;
        self.push_step(StepKind::Copy { target, source }, span)?;
        self.jump(point.blocks.join, span)?;
        self.current = point.blocks.short;
        let value = Constant::Boolean(point.short_value);
        self.push_step(StepKind::LoadConstant { target, value }, span)?;
        self.jump(point.blocks.join, span)?;
        self.current = point.blocks.join;
        results.push(target);
        Ok(())
    }
}

impl JoinPoint {
    // ====== create_join_point ====== //
    fn create_join_point(
        result: TemporaryId,
        blocks: ShortCircuitBlocks,
        short_value: bool,
        span: Span,
    ) -> Self {
        Self {
            result,
            blocks,
            short_value,
            span,
        }
    }
}
