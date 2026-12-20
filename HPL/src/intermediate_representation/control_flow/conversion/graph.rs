use super::{ConversionResult, Converter};
use crate::diagnostics::{ControlFlowError, Position, Span};
use crate::intermediate_representation::control_flow::{
    Block, BlockId, ControlFlowGraph, Step, StepKind, TemporaryId, Terminator, TerminatorKind,
    create_error,
};
use crate::intermediate_representation::{InstructionId, PrimitiveType};

pub(super) struct OpenBlock {
    steps: Vec<Step>,
    terminator: Option<Terminator>,
}

#[derive(Clone, Copy)]
pub(super) struct LoopContext {
    pub instruction: InstructionId,
    pub break_target: BlockId,
    pub continue_target: BlockId,
    pub break_depth: usize,
    pub continue_depth: usize,
}

impl Converter<'_> {
    // ====== begin_graph ====== //
    pub(super) fn begin_graph(&mut self, span: Span) -> ConversionResult<()> {
        self.current = self.new_block(span)?;
        Ok(())
    }

    // ====== new_block ====== //
    pub(super) fn new_block(&mut self, span: Span) -> ConversionResult<BlockId> {
        if self.totals.blocks >= self.limits.maximum_blocks {
            return Err(create_error(ControlFlowError::LimitExceeded, span));
        }
        self.totals.blocks += 1;
        self.blocks.push(OpenBlock {
            steps: Vec::new(),
            terminator: None,
        });
        Ok(self.blocks.len() - 1)
    }

    // ====== is_open ====== //
    pub(super) fn is_open(&self) -> bool {
        self.blocks[self.current].terminator.is_none()
    }

    // ====== allocate_temporary ====== //
    pub(super) fn allocate_temporary(
        &mut self,
        value_type: PrimitiveType,
        span: Span,
    ) -> ConversionResult<TemporaryId> {
        if self.totals.temporaries >= self.limits.maximum_temporaries {
            return Err(create_error(ControlFlowError::LimitExceeded, span));
        }
        self.totals.temporaries += 1;
        self.temporaries.push(value_type);
        Ok(self.temporaries.len() - 1)
    }

    // ====== push_step ====== //
    pub(super) fn push_step(&mut self, kind: StepKind, span: Span) -> ConversionResult<()> {
        if !self.is_open() {
            return Err(create_error(ControlFlowError::InvalidReference, span));
        }
        if self.totals.steps >= self.limits.maximum_steps {
            return Err(create_error(ControlFlowError::LimitExceeded, span));
        }
        self.totals.steps += 1;
        self.blocks[self.current].steps.push(Step { kind, span });
        Ok(())
    }

    // ====== jump ====== //
    pub(super) fn jump(&mut self, block: BlockId, span: Span) -> ConversionResult<()> {
        let kind = TerminatorKind::Jump(block);
        self.terminate(Terminator { kind, span })
    }

    // ====== terminate ====== //
    pub(super) fn terminate(&mut self, terminator: Terminator) -> ConversionResult<()> {
        if !self.is_open() {
            return Err(create_error(
                ControlFlowError::InvalidReference,
                terminator.span,
            ));
        }
        self.blocks[self.current].terminator = Some(terminator);
        Ok(())
    }

    // ====== finish_graph ====== //
    pub(super) fn finish_graph(&mut self) -> ConversionResult<ControlFlowGraph> {
        let span = Span::point(Position::default());
        let blocks = std::mem::take(&mut self.blocks)
            .into_iter()
            .map(|open| {
                open.terminator.map(|terminator| Block {
                    steps: open.steps,
                    terminator,
                })
            })
            .collect::<Option<Vec<_>>>()
            .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))?;
        self.current = 0;
        self.scope_depth = 0;
        self.loops.clear();
        Ok(ControlFlowGraph {
            temporaries: std::mem::take(&mut self.temporaries),
            blocks,
        })
    }
}
