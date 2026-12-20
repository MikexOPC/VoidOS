use super::super::GraphSubject;
use super::super::bitset::BitSet;
use super::super::references::check_references;
use super::tracked::{TrackedBindings, collect_tracked_bindings, read_step_binding};
use crate::diagnostics::{ControlFlowError, Diagnostic, Position, Span};
use crate::intermediate_representation::control_flow::traversal::{
    read_successors, reverse_postorder,
};
use crate::intermediate_representation::control_flow::{
    Block, BlockId, ControlFlowLimits, ControlFlowProgram, ENTRY_BLOCK, StepKind, create_error,
};
use crate::intermediate_representation::{BindingId, FunctionId, IntermediateProgram};

#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub struct LastUse {
    pub block: BlockId,
    pub step: usize,
    pub binding: BindingId,
}

struct Liveness<'graph> {
    subject: &'graph GraphSubject<'graph>,
    tracked: TrackedBindings,
    order: Vec<BlockId>,
}

// ====== find_last_binding_uses ====== //
pub fn find_last_binding_uses(
    program: &IntermediateProgram,
    flow: &ControlFlowProgram,
    function: FunctionId,
    limits: ControlFlowLimits,
) -> Result<Vec<LastUse>, Diagnostic> {
    let span = Span::point(Position::default());
    let (Some(graph), Some(metadata)) = (
        flow.functions.get(function),
        program.functions.get(function),
    ) else {
        return Err(create_error(ControlFlowError::InvalidReference, span));
    };
    check_references(program, graph, metadata.result_type)?;
    let subject = GraphSubject {
        program,
        graph,
        owner: Some(function),
        result_type: metadata.result_type,
    };
    let order = reverse_postorder(graph);
    let tracked = collect_tracked_bindings(&subject, &order);
    let liveness = Liveness {
        subject: &subject,
        tracked,
        order,
    };
    liveness.collect_last_uses(limits.maximum_analysis_cells)
}

impl Liveness<'_> {
    // ====== collect_last_uses ====== //
    fn collect_last_uses(&self, maximum_work: usize) -> Result<Vec<LastUse>, Diagnostic> {
        let count = self.tracked.count;
        let cells = self.subject.graph.blocks.len().checked_mul(count);
        if count == 0 {
            return Ok(Vec::new());
        }
        if cells.is_none_or(|cells| cells > maximum_work) {
            let span = self.subject.graph.blocks[ENTRY_BLOCK].terminator.span;
            return Err(create_error(ControlFlowError::LimitExceeded, span));
        }
        let live_out = self.solve(maximum_work)?;
        let mut uses = Vec::new();
        for &identifier in &self.order {
            let block = &self.subject.graph.blocks[identifier];
            let live = live_out[identifier]
                .clone()
                .unwrap_or(BitSet::create_empty(count));
            self.scan_block(identifier, (block, live), &mut uses);
        }
        uses.sort();
        Ok(uses)
    }

    // ====== solve ====== //
    fn solve(&self, maximum_work: usize) -> Result<Vec<Option<BitSet>>, Diagnostic> {
        let blocks = self.subject.graph.blocks.len();
        let mut live_in: Vec<Option<BitSet>> = vec![None; blocks];
        let mut live_out: Vec<Option<BitSet>> = vec![None; blocks];
        let mut work = 0usize;
        let mut is_changed = true;
        while is_changed {
            is_changed = false;
            for &identifier in self.order.iter().rev() {
                let block = &self.subject.graph.blocks[identifier];
                let out = self.merge_successors(block, &live_in);
                work = work.saturating_add(out.count_words() + block.steps.len());
                if work > maximum_work {
                    return Err(create_error(
                        ControlFlowError::LimitExceeded,
                        block.terminator.span,
                    ));
                }
                let mut entry = out.clone();
                self.apply_block_backward(block, &mut entry);
                is_changed |= live_in[identifier].as_ref() != Some(&entry);
                live_in[identifier] = Some(entry);
                live_out[identifier] = Some(out);
            }
        }
        Ok(live_out)
    }

    // ====== merge_successors ====== //
    fn merge_successors(&self, block: &Block, live_in: &[Option<BitSet>]) -> BitSet {
        let mut merged = BitSet::create_empty(self.tracked.count);
        for successor in read_successors(&block.terminator.kind) {
            if let Some(entry) = &live_in[successor] {
                merged.union_with(entry);
            }
        }
        merged
    }

    // ====== scan_block ====== //
    fn scan_block(&self, identifier: BlockId, state: (&Block, BitSet), uses: &mut Vec<LastUse>) {
        let (block, mut live) = state;
        for (position, step) in block.steps.iter().enumerate().rev() {
            let index = read_step_binding(&step.kind)
                .and_then(|binding| self.tracked.get(binding).map(|index| (binding, index)));
            if let Some((binding, index)) = index
                && is_use(&step.kind)
                && !live.contains(index)
            {
                uses.push(LastUse {
                    block: identifier,
                    step: position,
                    binding,
                });
            }
            self.apply_step_backward(&mut live, &step.kind);
        }
    }

    // ====== apply_block_backward ====== //
    fn apply_block_backward(&self, block: &Block, live: &mut BitSet) {
        for step in block.steps.iter().rev() {
            self.apply_step_backward(live, &step.kind);
        }
    }

    // ====== apply_step_backward ====== //
    fn apply_step_backward(&self, live: &mut BitSet, kind: &StepKind) {
        let Some(binding) = read_step_binding(kind) else {
            return;
        };
        let Some(index) = self.tracked.get(binding) else {
            return;
        };
        if is_use(kind) {
            live.insert(index);
        } else {
            live.remove(index);
        }
    }
}

// ====== is_use ====== //
fn is_use(kind: &StepKind) -> bool {
    matches!(
        kind,
        StepKind::LoadBinding { .. }
            | StepKind::IncrementBinding { .. }
            | StepKind::MoveBinding { .. }
            | StepKind::LoadField { .. }
            | StepKind::BorrowField { .. }
            | StepKind::StoreField { .. }
            | StepKind::BorrowBinding { .. }
    )
}
