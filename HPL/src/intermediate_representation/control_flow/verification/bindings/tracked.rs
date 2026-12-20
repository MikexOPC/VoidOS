use super::super::GraphSubject;
use crate::intermediate_representation::control_flow::{BlockId, StepKind};
use crate::intermediate_representation::{BindingId, BindingOwner};

pub(super) struct TrackedBindings {
    pub index: Vec<Option<usize>>,
    pub count: usize,
}

impl TrackedBindings {
    // ====== get ====== //
    pub(super) fn get(&self, binding: BindingId) -> Option<usize> {
        self.index.get(binding).copied().flatten()
    }
}

// ====== collect_tracked_bindings ====== //
pub(super) fn collect_tracked_bindings(
    subject: &GraphSubject,
    order: &[BlockId],
) -> TrackedBindings {
    let mut tracked = TrackedBindings {
        index: vec![None; subject.program.bindings.len()],
        count: 0,
    };
    for &identifier in order {
        for step in &subject.graph.blocks[identifier].steps {
            let Some(binding) = read_step_binding(&step.kind) else {
                continue;
            };
            if is_tracked(subject, binding) && tracked.index[binding].is_none() {
                tracked.index[binding] = Some(tracked.count);
                tracked.count += 1;
            }
        }
    }
    tracked
}

// ====== is_tracked ====== //
fn is_tracked(subject: &GraphSubject, binding: BindingId) -> bool {
    let is_global = subject.program.bindings[binding].owner == BindingOwner::Global;
    subject.owner.is_none() || !is_global
}

// ====== read_step_binding ====== //
pub(super) fn read_step_binding(kind: &StepKind) -> Option<BindingId> {
    match kind {
        StepKind::LoadBinding { binding, .. }
        | StepKind::DeclareBinding { binding, .. }
        | StepKind::StoreBinding { binding, .. }
        | StepKind::IncrementBinding { binding }
        | StepKind::ReadIntoBinding { binding, .. }
        | StepKind::MoveBinding { binding, .. }
        | StepKind::LoadField { binding, .. }
        | StepKind::BorrowField { binding, .. }
        | StepKind::StoreField { binding, .. }
        | StepKind::StorePath { binding, .. }
        | StepKind::BorrowBinding { binding, .. } => Some(*binding),
        _ => None,
    }
}

// ====== compute_declare_depths ====== //
pub(super) fn compute_declare_depths(
    subject: &GraphSubject,
    entry_depths: &[Option<usize>],
    tracked: &TrackedBindings,
) -> Vec<Option<usize>> {
    let mut depths = vec![None; tracked.count];
    for (identifier, block) in subject.graph.blocks.iter().enumerate() {
        let Some(mut depth) = entry_depths[identifier] else {
            continue;
        };
        for step in &block.steps {
            match &step.kind {
                StepKind::EnterScope => depth += 1,
                StepKind::LeaveScope => depth = depth.saturating_sub(1),
                StepKind::DeclareBinding { binding, .. } => {
                    if let Some(index) = tracked.get(*binding) {
                        depths[index].get_or_insert(depth);
                    }
                }
                _ => {}
            }
        }
    }
    depths
}
