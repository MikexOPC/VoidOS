use super::super::bitset::BitSet;
use crate::diagnostics::{ControlFlowError, Span};

pub(super) struct Violation {
    pub error: ControlFlowError,
    pub span: Span,
}

#[derive(Clone, PartialEq, Eq)]
pub(super) struct BindingState {
    available: BitSet,
    moved: BitSet,
}

impl BindingState {
    // ====== create_unreached ====== //
    pub fn create_unreached(count: usize) -> Self {
        Self {
            available: BitSet::create_full(count),
            moved: BitSet::create_empty(count),
        }
    }

    // ====== count_words ====== //
    pub fn count_words(&self) -> usize {
        self.available.count_words()
    }

    // ====== merge_with ====== //
    pub fn merge_with(&mut self, other: &BindingState) {
        self.available.intersect_with(&other.available);
        self.moved.union_with(&other.moved);
    }

    // ====== copy_from ====== //
    pub fn copy_from(&mut self, other: &BindingState) {
        self.available.copy_from(&other.available);
        self.moved.copy_from(&other.moved);
    }

    // ====== reset_entry ====== //
    pub fn reset_entry(&mut self, initial: &BitSet) {
        self.available.copy_from(initial);
        self.moved.fill_zero();
    }

    // ====== reset_unreached ====== //
    pub fn reset_unreached(&mut self) {
        self.available.fill_ones();
        self.moved.fill_zero();
    }

    // ====== end_scope ====== //
    pub fn end_scope(&mut self, bindings: &BitSet) {
        self.available.remove_all(bindings);
        self.moved.remove_all(bindings);
    }

    // ====== declare ====== //
    pub fn declare(&mut self, index: usize, span: Span) -> Option<Violation> {
        let is_duplicate = self.available.contains(index);
        self.reinitialize(index);
        is_duplicate.then_some(Violation {
            error: ControlFlowError::DuplicateDeclaration,
            span,
        })
    }

    // ====== reinitialize ====== //
    pub fn reinitialize(&mut self, index: usize) {
        self.available.insert(index);
        self.moved.remove(index);
    }

    // ====== move_out ====== //
    pub fn move_out(&mut self, index: usize, span: Span) -> Option<Violation> {
        let violation = self.require_available(index, span);
        self.available.remove(index);
        self.moved.insert(index);
        violation
    }

    // ====== require_available ====== //
    pub fn require_available(&self, index: usize, span: Span) -> Option<Violation> {
        if self.available.contains(index) {
            return None;
        }
        let error = if self.moved.contains(index) {
            ControlFlowError::UseAfterMove
        } else {
            ControlFlowError::UnavailableBinding
        };
        Some(Violation { error, span })
    }
}
