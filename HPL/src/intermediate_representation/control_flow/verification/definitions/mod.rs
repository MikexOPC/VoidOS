mod dataflow;
use super::bitset::BitSet;
use crate::diagnostics::{ControlFlowError, Diagnostic, Span};
use crate::intermediate_representation::control_flow::{
    BlockId, ControlFlowGraph, ControlFlowLimits, ENTRY_BLOCK, FlowPathStep, StepKind, TemporaryId,
    TerminatorKind, create_error,
};
use dataflow::Solver;

pub(super) struct CrossTemporaries {
    pub index: Vec<Option<usize>>,
    pub count: usize,
}

// ====== check_definitions ====== //
pub(super) fn check_definitions(
    graph: &ControlFlowGraph,
    order: &[BlockId],
    limits: ControlFlowLimits,
) -> Result<(), Diagnostic> {
    check_single_reads(graph, order)?;
    let cross = collect_cross_temporaries(graph, order);
    if cross.count == 0 {
        return Ok(());
    }
    let cells = graph.blocks.len().checked_mul(cross.count);
    if cells.is_none_or(|cells| cells > limits.maximum_analysis_cells) {
        let span = graph.blocks[ENTRY_BLOCK].terminator.span;
        return Err(create_error(ControlFlowError::LimitExceeded, span));
    }
    let mut solver = Solver::create_solver(graph, &cross, order, limits);
    solver.solve()?;
    check_cross_uses(graph, &cross, &solver)
}

// ====== check_single_reads ====== //
fn check_single_reads(graph: &ControlFlowGraph, order: &[BlockId]) -> Result<(), Diagnostic> {
    let mut is_read = vec![false; graph.temporaries.len()];
    for &identifier in order {
        let block = &graph.blocks[identifier];
        for step in &block.steps {
            visit_step_uses(&step.kind, |used| mark_read(&mut is_read, used, step.span))?;
        }
        if let Some(used) = read_terminator_use(&block.terminator.kind) {
            mark_read(&mut is_read, used, block.terminator.span)?;
        }
    }
    Ok(())
}

// ====== mark_read ====== //
fn mark_read(is_read: &mut [bool], temporary: TemporaryId, span: Span) -> Result<(), Diagnostic> {
    if is_read[temporary] {
        return Err(create_error(ControlFlowError::TemporaryReadTwice, span));
    }
    is_read[temporary] = true;
    Ok(())
}

// ====== collect_cross_temporaries ====== //
fn collect_cross_temporaries(graph: &ControlFlowGraph, order: &[BlockId]) -> CrossTemporaries {
    let mut cross = CrossTemporaries {
        index: vec![None; graph.temporaries.len()],
        count: 0,
    };
    let mut defined_in = vec![0usize; graph.temporaries.len()];
    for &identifier in order {
        let stamp = identifier + 1;
        let block = &graph.blocks[identifier];
        for step in &block.steps {
            let _ = visit_step_uses(&step.kind, |used| -> Result<(), ()> {
                if defined_in[used] != stamp && cross.index[used].is_none() {
                    cross.index[used] = Some(cross.count);
                    cross.count += 1;
                }
                Ok(())
            });
            if let Some(target) = read_step_target(&step.kind) {
                defined_in[target] = stamp;
            }
        }
        if let Some(used) = read_terminator_use(&block.terminator.kind)
            && defined_in[used] != stamp
            && cross.index[used].is_none()
        {
            cross.index[used] = Some(cross.count);
            cross.count += 1;
        }
    }
    cross
}

// ====== check_cross_uses ====== //
fn check_cross_uses(
    graph: &ControlFlowGraph,
    cross: &CrossTemporaries,
    solver: &Solver,
) -> Result<(), Diagnostic> {
    let mut defined_in = vec![0usize; graph.temporaries.len()];
    for (identifier, block) in graph.blocks.iter().enumerate() {
        let Some(entry) = solver.read_defined_on_entry(identifier) else {
            continue;
        };
        let stamp = identifier + 1;
        for step in &block.steps {
            visit_step_uses(&step.kind, |used| {
                require_defined((used, stamp), (&defined_in, cross, &entry), step.span)
            })?;
            if let Some(target) = read_step_target(&step.kind) {
                defined_in[target] = stamp;
            }
        }
        if let Some(used) = read_terminator_use(&block.terminator.kind) {
            let span = block.terminator.span;
            require_defined((used, stamp), (&defined_in, cross, &entry), span)?;
        }
    }
    Ok(())
}

// ====== require_defined ====== //
fn require_defined(
    used: (TemporaryId, usize),
    state: (&[usize], &CrossTemporaries, &BitSet),
    span: Span,
) -> Result<(), Diagnostic> {
    let (temporary, stamp) = used;
    let (defined_in, cross, entry) = state;
    if defined_in[temporary] == stamp {
        return Ok(());
    }
    let is_defined = cross.index[temporary].is_some_and(|index| entry.contains(index));
    if is_defined {
        return Ok(());
    }
    Err(create_error(ControlFlowError::UseBeforeDefinition, span))
}

// ====== visit_step_uses ====== //
fn visit_step_uses<E>(
    kind: &StepKind,
    mut visit: impl FnMut(TemporaryId) -> Result<(), E>,
) -> Result<(), E> {
    match kind {
        StepKind::CheckedNegate { operand, .. }
        | StepKind::LogicalNot { operand, .. }
        | StepKind::BitwiseNot { operand, .. } => visit(*operand),
        StepKind::RepeatArray { value, .. } => visit(*value),
        StepKind::LoadFieldOf { object, .. } => visit(*object),
        StepKind::Binary { left, right, .. } => {
            visit(*left)?;
            visit(*right)
        }
        StepKind::LoadIndex { array, index, .. } => {
            visit(*array)?;
            visit(*index)
        }
        StepKind::Call { arguments, .. } => {
            for &argument in arguments {
                visit(argument)?;
            }
            Ok(())
        }
        StepKind::Construct { fields, .. } => {
            for &field in fields {
                visit(field)?;
            }
            Ok(())
        }
        StepKind::ConstructArray { elements, .. } => {
            for &element in elements {
                visit(element)?;
            }
            Ok(())
        }
        StepKind::StorePath { path, source, .. } => {
            for step in path {
                if let FlowPathStep::Index(index) = step {
                    visit(*index)?;
                }
            }
            visit(*source)
        }
        StepKind::DeclareBinding { source, .. }
        | StepKind::StoreBinding { source, .. }
        | StepKind::StoreField { source, .. }
        | StepKind::Discard { source }
        | StepKind::Copy { source, .. } => visit(*source),
        _ => Ok(()),
    }
}

// ====== read_step_target ====== //
fn read_step_target(kind: &StepKind) -> Option<TemporaryId> {
    match kind {
        StepKind::LoadConstant { target, .. }
        | StepKind::LoadBinding { target, .. }
        | StepKind::CheckedNegate { target, .. }
        | StepKind::LogicalNot { target, .. }
        | StepKind::BitwiseNot { target, .. }
        | StepKind::Binary { target, .. }
        | StepKind::Call { target, .. }
        | StepKind::ReadIntoBinding { target, .. }
        | StepKind::MoveBinding { target, .. }
        | StepKind::BorrowBinding { target, .. }
        | StepKind::LoadField { target, .. }
        | StepKind::BorrowField { target, .. }
        | StepKind::Construct { target, .. }
        | StepKind::ConstructArray { target, .. }
        | StepKind::RepeatArray { target, .. }
        | StepKind::LoadIndex { target, .. }
        | StepKind::LoadFieldOf { target, .. }
        | StepKind::Copy { target, .. } => Some(*target),
        _ => None,
    }
}

// ====== read_terminator_use ====== //
fn read_terminator_use(kind: &TerminatorKind) -> Option<TemporaryId> {
    match kind {
        TerminatorKind::Branch { condition, .. } => Some(*condition),
        TerminatorKind::Return(operand) => *operand,
        _ => None,
    }
}
