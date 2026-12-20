use super::super::bitset::BitSet;
use super::{CrossTemporaries, read_step_target};
use crate::diagnostics::{ControlFlowError, Diagnostic};
use crate::intermediate_representation::control_flow::traversal::read_successors;
use crate::intermediate_representation::control_flow::{
    BlockId, ControlFlowGraph, ControlFlowLimits, ENTRY_BLOCK, create_error,
};

pub(super) struct Solver<'graph> {
    graph: &'graph ControlFlowGraph,
    cross: &'graph CrossTemporaries,
    order: &'graph [BlockId],
    predecessors: Vec<Vec<BlockId>>,
    maximum_work: usize,
    work: usize,
    defined_at_exit: Vec<Option<BitSet>>,
}

impl<'graph> Solver<'graph> {
    // ====== create_solver ====== //
    pub(super) fn create_solver(
        graph: &'graph ControlFlowGraph,
        cross: &'graph CrossTemporaries,
        order: &'graph [BlockId],
        limits: ControlFlowLimits,
    ) -> Self {
        let mut predecessors = vec![Vec::new(); graph.blocks.len()];
        for &identifier in order {
            for successor in read_successors(&graph.blocks[identifier].terminator.kind) {
                predecessors[successor].push(identifier);
            }
        }
        Self {
            graph,
            cross,
            order,
            predecessors,
            maximum_work: limits.maximum_analysis_cells,
            work: 0,
            defined_at_exit: vec![None; graph.blocks.len()],
        }
    }

    // ====== solve ====== //
    pub(super) fn solve(&mut self) -> Result<(), Diagnostic> {
        let mut dirty = vec![false; self.graph.blocks.len()];
        for &identifier in self.order {
            dirty[identifier] = true;
        }
        let mut scratch = BitSet::create_empty(self.cross.count);
        let mut any_dirty = true;
        while any_dirty {
            any_dirty = false;
            for position in 0..self.order.len() {
                let identifier = self.order[position];
                if !dirty[identifier] {
                    continue;
                }
                dirty[identifier] = false;
                if self.solve_block(identifier, &mut scratch)? {
                    for successor in read_successors(&self.graph.blocks[identifier].terminator.kind)
                    {
                        dirty[successor] = true;
                        any_dirty = true;
                    }
                }
            }
        }
        Ok(())
    }

    // ====== read_defined_on_entry ====== //
    pub(super) fn read_defined_on_entry(&self, identifier: BlockId) -> Option<BitSet> {
        self.defined_at_exit[identifier].as_ref().map(|_| {
            let mut out = BitSet::create_empty(self.cross.count);
            self.merge_predecessors_into(identifier, &mut out);
            out
        })
    }

    // ====== solve_block ====== //
    fn solve_block(
        &mut self,
        identifier: BlockId,
        scratch: &mut BitSet,
    ) -> Result<bool, Diagnostic> {
        let block = &self.graph.blocks[identifier];
        self.merge_predecessors_into(identifier, scratch);
        self.work = self
            .work
            .saturating_add(scratch.count_words() + block.steps.len());
        if self.work > self.maximum_work {
            let span = block.terminator.span;
            return Err(create_error(ControlFlowError::LimitExceeded, span));
        }
        for step in &block.steps {
            let target = read_step_target(&step.kind);
            if let Some(index) = target.and_then(|target| self.cross.index[target]) {
                scratch.insert(index);
            }
        }
        if let Some(existing) = self.defined_at_exit[identifier].as_mut() {
            if *existing == *scratch {
                return Ok(false);
            }
            existing.copy_from(scratch);
            return Ok(true);
        }
        self.defined_at_exit[identifier] = Some(scratch.clone());
        Ok(true)
    }

    // ====== merge_predecessors_into ====== //
    fn merge_predecessors_into(&self, identifier: BlockId, out: &mut BitSet) {
        if identifier == ENTRY_BLOCK {
            out.fill_zero();
            return;
        }
        let mut has_any = false;
        for &predecessor in &self.predecessors[identifier] {
            let Some(exit) = &self.defined_at_exit[predecessor] else {
                continue;
            };
            if has_any {
                out.intersect_with(exit);
            } else {
                out.copy_from(exit);
                has_any = true;
            }
        }
        if !has_any {
            out.fill_ones();
        }
    }
}
