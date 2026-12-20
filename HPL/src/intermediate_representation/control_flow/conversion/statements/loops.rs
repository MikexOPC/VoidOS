use super::super::graph::LoopContext;
use super::{ConversionResult, Converter, LoopTest, Work};
use crate::diagnostics::{ControlFlowError, Span};
use crate::intermediate_representation::control_flow::{
    BlockId, StepKind, Terminator, TerminatorKind, create_error,
};
use crate::intermediate_representation::{ExpressionId, InstructionId, InstructionKind};

struct WhileBlocks {
    header: BlockId,
    body: BlockId,
    exit: BlockId,
}

struct ForBlocks {
    header: BlockId,
    body: BlockId,
    update: BlockId,
    leave: BlockId,
    exit: BlockId,
}

struct ForParts {
    statements: [InstructionId; 3],
    condition: ExpressionId,
    span: Span,
}

impl Converter<'_> {
    // ====== schedule_while ====== //
    pub(super) fn schedule_while(
        &mut self,
        identifier: InstructionId,
        work: &mut Vec<Work>,
    ) -> ConversionResult<()> {
        let program = self.program;
        let instruction = &program.instructions[identifier];
        let span = instruction.span;
        let InstructionKind::While { condition, body } = &instruction.kind else {
            return Err(create_error(ControlFlowError::InvalidReference, span));
        };
        let blocks = WhileBlocks {
            header: self.new_block(span)?,
            body: self.new_block(span)?,
            exit: self.new_block(span)?,
        };
        self.jump(blocks.header, span)?;
        self.loops.push(LoopContext {
            instruction: identifier,
            break_target: blocks.exit,
            continue_target: blocks.header,
            break_depth: self.scope_depth,
            continue_depth: self.scope_depth,
        });
        work.extend(create_while_work((*condition, *body), &blocks, span));
        Ok(())
    }

    // ====== schedule_for ====== //
    pub(super) fn schedule_for(
        &mut self,
        identifier: InstructionId,
        work: &mut Vec<Work>,
    ) -> ConversionResult<()> {
        let program = self.program;
        let instruction = &program.instructions[identifier];
        let span = instruction.span;
        let InstructionKind::For {
            initializer,
            condition,
            update,
            body,
        } = &instruction.kind
        else {
            return Err(create_error(ControlFlowError::InvalidReference, span));
        };
        let parts = ForParts {
            statements: [*initializer, *update, *body],
            condition: *condition,
            span,
        };
        let blocks = self.enter_for_scope(identifier, span)?;
        work.extend(create_for_work(&parts, &blocks));
        Ok(())
    }

    // ====== enter_for_scope ====== //
    fn enter_for_scope(
        &mut self,
        identifier: InstructionId,
        span: Span,
    ) -> ConversionResult<ForBlocks> {
        let blocks = ForBlocks {
            header: self.new_block(span)?,
            body: self.new_block(span)?,
            update: self.new_block(span)?,
            leave: self.new_block(span)?,
            exit: self.new_block(span)?,
        };
        self.push_step(StepKind::EnterScope, span)?;
        self.scope_depth += 1;
        self.loops.push(LoopContext {
            instruction: identifier,
            break_target: blocks.exit,
            continue_target: blocks.update,
            break_depth: self.scope_depth - 1,
            continue_depth: self.scope_depth,
        });
        Ok(blocks)
    }

    // ====== test_condition ====== //
    pub(super) fn test_condition(&mut self, test: LoopTest) -> ConversionResult<()> {
        let condition = self.convert_expression(test.condition)?;
        let kind = TerminatorKind::Branch {
            condition,
            if_true: test.if_true,
            if_false: test.if_false,
        };
        self.terminate(Terminator {
            kind,
            span: test.span,
        })
    }

    // ====== convert_break ====== //
    pub(super) fn convert_break(
        &mut self,
        target: InstructionId,
        span: Span,
    ) -> ConversionResult<()> {
        let context = self.find_loop(target, span)?;
        self.jump_out_of_scopes(context.break_depth, context.break_target, span)
    }

    // ====== convert_continue ====== //
    pub(super) fn convert_continue(
        &mut self,
        target: InstructionId,
        span: Span,
    ) -> ConversionResult<()> {
        let context = self.find_loop(target, span)?;
        self.jump_out_of_scopes(context.continue_depth, context.continue_target, span)
    }

    // ====== jump_out_of_scopes ====== //
    fn jump_out_of_scopes(
        &mut self,
        kept_depth: usize,
        block: BlockId,
        span: Span,
    ) -> ConversionResult<()> {
        let count = self
            .scope_depth
            .checked_sub(kept_depth)
            .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))?;
        self.emit_scope_exits(count, span)?;
        self.jump(block, span)
    }
}

// ====== create_while_work ====== //
fn create_while_work(
    parts: (ExpressionId, InstructionId),
    blocks: &WhileBlocks,
    span: Span,
) -> [Work; 7] {
    let (condition, body) = parts;
    let test = LoopTest {
        condition,
        if_true: blocks.body,
        if_false: blocks.exit,
        span,
    };
    [
        Work::StartBlock(blocks.exit),
        Work::ExitLoop,
        Work::JumpIfOpen(blocks.header, span),
        Work::Statement(body),
        Work::StartBlock(blocks.body),
        Work::TestCondition(test),
        Work::StartBlock(blocks.header),
    ]
}

// ====== create_for_work ====== //
fn create_for_work(parts: &ForParts, blocks: &ForBlocks) -> [Work; 15] {
    let span = parts.span;
    let [initializer, update, body] = parts.statements;
    let test = LoopTest {
        condition: parts.condition,
        if_true: blocks.body,
        if_false: blocks.leave,
        span,
    };
    [
        Work::StartBlock(blocks.exit),
        Work::JumpIfOpen(blocks.exit, span),
        Work::LeaveScope(span),
        Work::StartBlock(blocks.leave),
        Work::ExitLoop,
        Work::JumpIfOpen(blocks.header, span),
        Work::Statement(update),
        Work::StartBlock(blocks.update),
        Work::JumpIfOpen(blocks.update, span),
        Work::Statement(body),
        Work::StartBlock(blocks.body),
        Work::TestCondition(test),
        Work::StartBlock(blocks.header),
        Work::JumpIfOpen(blocks.header, span),
        Work::Statement(initializer),
    ]
}
