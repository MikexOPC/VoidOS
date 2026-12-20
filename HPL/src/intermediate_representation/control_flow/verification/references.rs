use super::typing::check_step_types;
use crate::diagnostics::{ControlFlowError, Diagnostic, Position, Span};
use crate::intermediate_representation::control_flow::{
    ControlFlowGraph, Terminator, TerminatorKind, create_error,
};
use crate::intermediate_representation::{IntermediateProgram, PrimitiveType};

pub(super) struct GraphContext<'graph> {
    pub program: &'graph IntermediateProgram,
    pub graph: &'graph ControlFlowGraph,
}

impl GraphContext<'_> {
    // ====== read_temporary_type ====== //
    pub fn read_temporary_type(
        &self,
        temporary: usize,
        span: Span,
    ) -> Result<PrimitiveType, Diagnostic> {
        self.graph
            .temporaries
            .get(temporary)
            .copied()
            .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))
    }
}

// ====== check_references ====== //
pub(super) fn check_references(
    program: &IntermediateProgram,
    graph: &ControlFlowGraph,
    result_type: PrimitiveType,
) -> Result<(), Diagnostic> {
    if graph.blocks.is_empty() {
        let span = Span::point(Position::default());
        return Err(create_error(ControlFlowError::InvalidReference, span));
    }
    let context = GraphContext { program, graph };
    for block in &graph.blocks {
        for step in &block.steps {
            check_step_types(&context, step)?;
        }
        check_terminator(&context, &block.terminator, result_type)?;
    }
    Ok(())
}

// ====== check_terminator ====== //
fn check_terminator(
    context: &GraphContext,
    terminator: &Terminator,
    result_type: PrimitiveType,
) -> Result<(), Diagnostic> {
    let span = terminator.span;
    match terminator.kind {
        TerminatorKind::Jump(block) => check_block(context, block, span),
        TerminatorKind::Branch {
            condition,
            if_true,
            if_false,
        } => {
            let condition_type = context.read_temporary_type(condition, span)?;
            expect_type(condition_type, PrimitiveType::Boolean, span)?;
            check_block(context, if_true, span)?;
            check_block(context, if_false, span)
        }
        TerminatorKind::Return(None) => expect_type(PrimitiveType::Void, result_type, span),
        TerminatorKind::Return(Some(operand)) => {
            let operand_type = context.read_temporary_type(operand, span)?;
            expect_type(operand_type, result_type, span)
        }
        TerminatorKind::Unreachable => Ok(()),
    }
}

// ====== check_block ====== //
fn check_block(context: &GraphContext, block: usize, span: Span) -> Result<(), Diagnostic> {
    if block < context.graph.blocks.len() {
        return Ok(());
    }
    Err(create_error(ControlFlowError::InvalidReference, span))
}

// ====== expect_type ====== //
pub(super) fn expect_type(
    actual: PrimitiveType,
    expected: PrimitiveType,
    span: Span,
) -> Result<(), Diagnostic> {
    if actual == expected {
        return Ok(());
    }
    Err(create_error(ControlFlowError::TypeMismatch, span))
}
