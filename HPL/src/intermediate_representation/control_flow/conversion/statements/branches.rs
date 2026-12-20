use super::{ConversionResult, Converter, Work};
use crate::diagnostics::{ControlFlowError, Span};
use crate::intermediate_representation::control_flow::{
    BlockId, Terminator, TerminatorKind, create_error,
};
use crate::intermediate_representation::{InstructionId, InstructionKind};

struct IfBlocks {
    then_start: BlockId,
    else_start: BlockId,
    join: BlockId,
}

impl Converter<'_> {
    // ====== convert_control_statement ====== //
    pub(super) fn convert_control_statement(
        &mut self,
        identifier: InstructionId,
        work: &mut Vec<Work>,
    ) -> ConversionResult<()> {
        let program = self.program;
        let instruction = &program.instructions[identifier];
        let span = instruction.span;
        match &instruction.kind {
            InstructionKind::Break(target) => self.convert_break(*target, span),
            InstructionKind::Continue(target) => self.convert_continue(*target, span),
            InstructionKind::If { .. } => self.schedule_if(identifier, work),
            InstructionKind::While { .. } => self.schedule_while(identifier, work),
            InstructionKind::For { .. } => self.schedule_for(identifier, work),
            _ => Err(create_error(ControlFlowError::Unsupported, span)),
        }
    }

    // ====== schedule_if ====== //
    fn schedule_if(
        &mut self,
        identifier: InstructionId,
        work: &mut Vec<Work>,
    ) -> ConversionResult<()> {
        let program = self.program;
        let instruction = &program.instructions[identifier];
        let span = instruction.span;
        let InstructionKind::If {
            condition,
            then_block,
            else_branch,
        } = &instruction.kind
        else {
            return Err(create_error(ControlFlowError::InvalidReference, span));
        };
        let condition = self.convert_expression(*condition)?;
        let blocks = self.create_if_blocks(*else_branch, span)?;
        let kind = TerminatorKind::Branch {
            condition,
            if_true: blocks.then_start,
            if_false: blocks.else_start,
        };
        self.terminate(Terminator { kind, span })?;
        work.extend(create_if_work((*then_block, *else_branch), &blocks, span));
        Ok(())
    }

    // ====== create_if_blocks ====== //
    fn create_if_blocks(
        &mut self,
        else_branch: Option<InstructionId>,
        span: Span,
    ) -> ConversionResult<IfBlocks> {
        let then_start = self.new_block(span)?;
        let join = self.new_block(span)?;
        let else_start = match else_branch {
            Some(_) => self.new_block(span)?,
            None => join,
        };
        Ok(IfBlocks {
            then_start,
            else_start,
            join,
        })
    }
}

// ====== create_if_work ====== //
fn create_if_work(
    branches: (InstructionId, Option<InstructionId>),
    blocks: &IfBlocks,
    span: Span,
) -> Vec<Work> {
    let (then_block, else_branch) = branches;
    let mut work = vec![Work::StartBlock(blocks.join)];
    if let Some(branch) = else_branch {
        work.extend([
            Work::JumpIfOpen(blocks.join, span),
            Work::Statement(branch),
            Work::StartBlock(blocks.else_start),
        ]);
    }
    work.extend([
        Work::JumpIfOpen(blocks.join, span),
        Work::Statement(then_block),
        Work::StartBlock(blocks.then_start),
    ]);
    work
}
