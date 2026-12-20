use crate::diagnostics::{ControlFlowError, Diagnostic, Span};
use crate::intermediate_representation::control_flow::traversal::read_successors;
use crate::intermediate_representation::control_flow::{
    ControlFlowGraph, ENTRY_BLOCK, StepKind, TerminatorKind, create_error,
};

// ====== check_scope_depths ====== //
pub(super) fn check_scope_depths(
    graph: &ControlFlowGraph,
) -> Result<Vec<Option<usize>>, Diagnostic> {
    let mut entry_depths: Vec<Option<usize>> = vec![None; graph.blocks.len()];
    entry_depths[ENTRY_BLOCK] = Some(0);
    let mut pending = vec![ENTRY_BLOCK];
    while let Some(identifier) = pending.pop() {
        let block = &graph.blocks[identifier];
        let mut depth = entry_depths[identifier].unwrap_or(0);
        for step in &block.steps {
            depth = apply_step(depth, &step.kind, step.span)?;
        }
        let span = block.terminator.span;
        for successor in read_successors(&block.terminator.kind) {
            match entry_depths[successor] {
                None => {
                    entry_depths[successor] = Some(depth);
                    pending.push(successor);
                }
                Some(known) if known != depth => return Err(scope_error(span)),
                Some(_) => {}
            }
        }
        if matches!(block.terminator.kind, TerminatorKind::Return(_)) && depth != 0 {
            return Err(scope_error(span));
        }
    }
    Ok(entry_depths)
}

// ====== apply_step ====== //
fn apply_step(depth: usize, kind: &StepKind, span: Span) -> Result<usize, Diagnostic> {
    match kind {
        StepKind::EnterScope => depth.checked_add(1).ok_or_else(|| scope_error(span)),
        StepKind::LeaveScope => depth.checked_sub(1).ok_or_else(|| scope_error(span)),
        _ => Ok(depth),
    }
}

// ====== scope_error ====== //
fn scope_error(span: Span) -> Diagnostic {
    create_error(ControlFlowError::ScopeMismatch, span)
}
