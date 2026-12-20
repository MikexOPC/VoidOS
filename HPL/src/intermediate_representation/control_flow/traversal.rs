use super::{BlockId, ControlFlowGraph, ENTRY_BLOCK, TerminatorKind};

// ====== read_successors ====== //
pub(super) fn read_successors(kind: &TerminatorKind) -> Vec<BlockId> {
    match kind {
        TerminatorKind::Jump(block) => vec![*block],
        TerminatorKind::Branch {
            if_true, if_false, ..
        } => vec![*if_true, *if_false],
        TerminatorKind::Return(_) | TerminatorKind::Unreachable => Vec::new(),
    }
}

// ====== reverse_postorder ====== //
pub(super) fn reverse_postorder(graph: &ControlFlowGraph) -> Vec<BlockId> {
    let mut is_visited = vec![false; graph.blocks.len()];
    let mut order = Vec::new();
    let mut stack = vec![(ENTRY_BLOCK, 0usize)];
    is_visited[ENTRY_BLOCK] = true;
    while let Some((identifier, next)) = stack.pop() {
        let successors = read_successors(&graph.blocks[identifier].terminator.kind);
        let Some(&successor) = successors.get(next) else {
            order.push(identifier);
            continue;
        };
        stack.push((identifier, next + 1));
        if !is_visited[successor] {
            is_visited[successor] = true;
            stack.push((successor, 0));
        }
    }
    order.reverse();
    order
}
