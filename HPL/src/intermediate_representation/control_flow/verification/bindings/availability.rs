use super::super::GraphSubject;
use super::super::bitset::BitSet;
use super::state::{BindingState, Violation};
use super::tracked::read_step_binding;
use super::tracked::{TrackedBindings, collect_tracked_bindings, compute_declare_depths};
use crate::diagnostics::{ControlFlowError, Diagnostic, Span};
use crate::intermediate_representation::control_flow::traversal::read_successors;
use crate::intermediate_representation::control_flow::{
    Block, BlockId, ControlFlowLimits, ENTRY_BLOCK, StepKind, create_error,
};

struct Model<'graph> {
    subject: &'graph GraphSubject<'graph>,
    tracked: TrackedBindings,
    kills: Vec<BitSet>,
    initial: BitSet,
    order: Vec<BlockId>,
    entry_depths: &'graph [Option<usize>],
    predecessors: Vec<Vec<BlockId>>,
}

// ====== check_binding_availability ====== //
pub(in crate::intermediate_representation::control_flow::verification) fn check_binding_availability(
    subject: &GraphSubject,
    order: Vec<BlockId>,
    entry_depths: &[Option<usize>],
    limits: ControlFlowLimits,
) -> Result<(), Diagnostic> {
    let tracked = collect_tracked_bindings(subject, &order);
    if tracked.count == 0 {
        return Ok(());
    }
    let cells = subject.graph.blocks.len().checked_mul(tracked.count);
    if cells.is_none_or(|cells| cells > limits.maximum_analysis_cells) {
        let span = subject.graph.blocks[ENTRY_BLOCK].terminator.span;
        return Err(create_error(ControlFlowError::LimitExceeded, span));
    }
    let model = Model::build_model(subject, entry_depths, (tracked, order));
    let exits = model.solve(limits.maximum_analysis_cells)?;
    model.report_first_violation(&exits)
}

impl<'graph> Model<'graph> {
    // ====== build_model ====== //
    fn build_model(
        subject: &'graph GraphSubject<'graph>,
        entry_depths: &'graph [Option<usize>],
        parts: (TrackedBindings, Vec<BlockId>),
    ) -> Self {
        let (tracked, order) = parts;
        let declare_depths = compute_declare_depths(subject, entry_depths, &tracked);
        let kills = create_kill_sets(&declare_depths, tracked.count);
        let initial = create_initial_set(subject, &tracked);
        let predecessors = collect_predecessors(subject, &order);
        Self {
            subject,
            tracked,
            kills,
            initial,
            order,
            entry_depths,
            predecessors,
        }
    }

    // ====== solve ====== //
    fn solve(&self, maximum_work: usize) -> Result<Vec<Option<BindingState>>, Diagnostic> {
        let blocks_len = self.subject.graph.blocks.len();
        let mut exits: Vec<Option<BindingState>> = vec![None; blocks_len];
        let mut dirty = vec![false; blocks_len];
        for &identifier in &self.order {
            dirty[identifier] = true;
        }
        let mut scratch = BindingState::create_unreached(self.tracked.count);
        let mut work = 0usize;
        let mut any_dirty = true;
        while any_dirty {
            any_dirty = false;
            for &identifier in &self.order {
                if !dirty[identifier] {
                    continue;
                }
                dirty[identifier] = false;
                let block = &self.subject.graph.blocks[identifier];
                self.merge_predecessors_into(identifier, &exits, &mut scratch);
                work = work.saturating_add(scratch.count_words() + block.steps.len());
                if work > maximum_work {
                    let span = block.terminator.span;
                    return Err(create_error(ControlFlowError::LimitExceeded, span));
                }
                let _ = self.walk_block_in_place(
                    block,
                    &mut scratch,
                    self.read_entry_depth(identifier),
                );
                let changed = if let Some(existing) = exits[identifier].as_mut() {
                    if *existing == scratch {
                        false
                    } else {
                        existing.copy_from(&scratch);
                        true
                    }
                } else {
                    exits[identifier] = Some(scratch.clone());
                    true
                };
                if changed {
                    for successor in read_successors(&block.terminator.kind) {
                        dirty[successor] = true;
                        any_dirty = true;
                    }
                }
            }
        }
        Ok(exits)
    }

    // ====== report_first_violation ====== //
    fn report_first_violation(&self, exits: &[Option<BindingState>]) -> Result<(), Diagnostic> {
        let mut scratch = BindingState::create_unreached(self.tracked.count);
        for (identifier, block) in self.subject.graph.blocks.iter().enumerate() {
            if exits[identifier].is_none() {
                continue;
            }
            self.merge_predecessors_into(identifier, exits, &mut scratch);
            let violation =
                self.walk_block_in_place(block, &mut scratch, self.read_entry_depth(identifier));
            if let Some(violation) = violation {
                return Err(create_error(violation.error, violation.span));
            }
        }
        Ok(())
    }

    // ====== read_entry_depth ====== //
    fn read_entry_depth(&self, identifier: BlockId) -> usize {
        self.entry_depths[identifier].unwrap_or(0)
    }

    // ====== merge_predecessors_into ====== //
    fn merge_predecessors_into(
        &self,
        identifier: BlockId,
        exits: &[Option<BindingState>],
        out: &mut BindingState,
    ) {
        if identifier == ENTRY_BLOCK {
            out.reset_entry(&self.initial);
            return;
        }
        let mut has_any = false;
        for exit in self.predecessors[identifier]
            .iter()
            .filter_map(|&predecessor| exits[predecessor].as_ref())
        {
            if has_any {
                out.merge_with(exit);
            } else {
                out.copy_from(exit);
                has_any = true;
            }
        }
        if !has_any {
            out.reset_unreached();
        }
    }

    // ====== walk_block_in_place ====== //
    fn walk_block_in_place(
        &self,
        block: &Block,
        state: &mut BindingState,
        entry_depth: usize,
    ) -> Option<Violation> {
        let mut depth = entry_depth;
        let mut violation = None;
        for step in &block.steps {
            match &step.kind {
                StepKind::EnterScope => depth += 1,
                StepKind::LeaveScope => {
                    if let Some(kill) = self.kills.get(depth) {
                        state.end_scope(kill);
                    }
                    depth = depth.saturating_sub(1);
                }
                kind => {
                    let found = self.apply_binding_step(state, kind, step.span);
                    violation = violation.or(found);
                }
            }
        }
        violation
    }

    // ====== apply_binding_step ====== //
    fn apply_binding_step(
        &self,
        state: &mut BindingState,
        kind: &StepKind,
        span: Span,
    ) -> Option<Violation> {
        let binding = read_step_binding(kind)?;
        let index = self.tracked.get(binding)?;
        let value_type = self.subject.program.bindings[binding].value_type;
        let is_move_type = self.subject.program.is_move_type(value_type);
        match kind {
            StepKind::DeclareBinding { .. } => state.declare(index, span),
            StepKind::StoreBinding { .. } if is_move_type => {
                state.reinitialize(index);
                None
            }
            StepKind::MoveBinding { .. } => state.move_out(index, span),
            _ => state.require_available(index, span),
        }
    }
}

// ====== create_kill_sets ====== //
fn create_kill_sets(declare_depths: &[Option<usize>], count: usize) -> Vec<BitSet> {
    let maximum_depth = declare_depths.iter().flatten().copied().max().unwrap_or(0);
    let mut kills = vec![BitSet::create_empty(count); maximum_depth + 1];
    for (index, depth) in declare_depths.iter().enumerate() {
        if let Some(depth) = depth.filter(|depth| *depth > 0) {
            kills[depth].insert(index);
        }
    }
    kills
}

// ====== create_initial_set ====== //
fn create_initial_set(subject: &GraphSubject, tracked: &TrackedBindings) -> BitSet {
    let mut initial = BitSet::create_empty(tracked.count);
    let parameters = subject.owner.map_or(&[][..], |owner| {
        &subject.program.functions[owner].parameters
    });
    for index in parameters
        .iter()
        .filter_map(|&binding| tracked.get(binding))
    {
        initial.insert(index);
    }
    initial
}

// ====== collect_predecessors ====== //
fn collect_predecessors(subject: &GraphSubject, order: &[BlockId]) -> Vec<Vec<BlockId>> {
    let mut predecessors = vec![Vec::new(); subject.graph.blocks.len()];
    for &identifier in order {
        let block = &subject.graph.blocks[identifier];
        for successor in read_successors(&block.terminator.kind) {
            predecessors[successor].push(identifier);
        }
    }
    predecessors
}
