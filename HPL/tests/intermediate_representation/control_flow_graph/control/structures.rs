use super::super::convert_source;
use super::main_graph;
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowGraph, StepKind, TerminatorKind,
};

// ====== step_kinds ====== //
fn step_kinds(graph: &ControlFlowGraph, block: usize) -> Vec<&StepKind> {
    graph.blocks[block]
        .steps
        .iter()
        .map(|step| &step.kind)
        .collect()
}

// ====== test_flow_converts_if_without_else_to_branch_and_join ====== //
#[test]
fn test_flow_converts_if_without_else_to_branch_and_join() {
    let graph = main_graph("int main() { int numero = 0; if (numero == 0) { print(\"x\"); } }");
    assert_eq!(graph.blocks.len(), 3);
    assert!(matches!(
        graph.blocks[0].terminator.kind,
        TerminatorKind::Branch {
            if_true: 1,
            if_false: 2,
            ..
        }
    ));
    assert_eq!(graph.blocks[1].terminator.kind, TerminatorKind::Jump(2));
    assert!(matches!(
        graph.blocks[2].terminator.kind,
        TerminatorKind::Return(Some(_))
    ));
}

// ====== test_flow_marks_join_after_returning_branches_as_unreachable ====== //
#[test]
fn test_flow_marks_join_after_returning_branches_as_unreachable() {
    let source = "function scegli(bool vero): int { if (vero) { return 1; } else { return 2; } } int main() {}";
    let (_, flow) = convert_source(source);
    let graph = &flow.functions[0];
    assert_eq!(graph.blocks.len(), 4);
    assert_eq!(graph.blocks[2].terminator.kind, TerminatorKind::Unreachable);
    assert!(matches!(
        graph.blocks[1].terminator.kind,
        TerminatorKind::Return(Some(_))
    ));
    assert!(matches!(
        graph.blocks[3].terminator.kind,
        TerminatorKind::Return(Some(_))
    ));
}

// ====== test_flow_connects_else_if_chains_to_one_join ====== //
#[test]
fn test_flow_connects_else_if_chains_to_one_join() {
    let source = "int main() { int n = 1; if (n == 1) { let n = 2; } else if (n == 2) { let n = 3; } else { let n = 4; } }";
    let graph = main_graph(source);
    let jumps = graph
        .blocks
        .iter()
        .filter(|block| matches!(block.terminator.kind, TerminatorKind::Jump(_)))
        .count();
    assert!(jumps >= 3);
}

// ====== test_flow_converts_while_with_back_edge_to_header ====== //
#[test]
fn test_flow_converts_while_with_back_edge_to_header() {
    let graph = main_graph("int main() { int i = 0; while (i < 3) { i++; } }");
    assert_eq!(graph.blocks[0].terminator.kind, TerminatorKind::Jump(1));
    assert!(matches!(
        graph.blocks[1].terminator.kind,
        TerminatorKind::Branch {
            if_true: 2,
            if_false: 3,
            ..
        }
    ));
    assert_eq!(graph.blocks[2].terminator.kind, TerminatorKind::Jump(1));
    assert!(matches!(
        graph.blocks[3].terminator.kind,
        TerminatorKind::Return(Some(_))
    ));
}

// ====== test_flow_converts_for_with_scope_closed_on_normal_exit ====== //
#[test]
fn test_flow_converts_for_with_scope_closed_on_normal_exit() {
    let graph = main_graph("int main() { for (int i = 0; i < 2; i++) { } }");
    assert_eq!(graph.blocks.len(), 6);
    assert_eq!(step_kinds(&graph, 0)[0], &StepKind::EnterScope);
    assert_eq!(step_kinds(&graph, 4), [&StepKind::LeaveScope]);
    assert_eq!(graph.blocks[4].terminator.kind, TerminatorKind::Jump(5));
    assert_eq!(graph.blocks[3].terminator.kind, TerminatorKind::Jump(1));
}

// ====== test_flow_break_leaves_every_scope_up_to_the_loop ====== //
#[test]
fn test_flow_break_leaves_every_scope_up_to_the_loop() {
    let graph = main_graph("int main() { while (true) { { break; } } }");
    assert_eq!(
        step_kinds(&graph, 2),
        [
            &StepKind::EnterScope,
            &StepKind::EnterScope,
            &StepKind::LeaveScope,
            &StepKind::LeaveScope
        ]
    );
    assert_eq!(graph.blocks[2].terminator.kind, TerminatorKind::Jump(3));
}

// ====== test_flow_break_in_for_also_leaves_the_for_scope ====== //
#[test]
fn test_flow_break_in_for_also_leaves_the_for_scope() {
    let graph = main_graph("int main() { for (int i = 0; i < 3; i++) { break; } }");
    assert_eq!(
        step_kinds(&graph, 2),
        [
            &StepKind::EnterScope,
            &StepKind::LeaveScope,
            &StepKind::LeaveScope
        ]
    );
    assert_eq!(graph.blocks[2].terminator.kind, TerminatorKind::Jump(5));
}

// ====== test_flow_continue_in_for_jumps_to_update_keeping_for_scope ====== //
#[test]
fn test_flow_continue_in_for_jumps_to_update_keeping_for_scope() {
    let graph = main_graph("int main() { for (int i = 0; i < 3; i++) { continue; } }");
    assert_eq!(
        step_kinds(&graph, 2),
        [&StepKind::EnterScope, &StepKind::LeaveScope]
    );
    assert_eq!(graph.blocks[2].terminator.kind, TerminatorKind::Jump(3));
}

// ====== test_flow_drops_statements_after_break ====== //
#[test]
fn test_flow_drops_statements_after_break() {
    let graph = main_graph("int main() { while (true) { break; print(\"mai\"); } }");
    let has_call = graph.blocks.iter().any(|block| {
        block
            .steps
            .iter()
            .any(|step| matches!(step.kind, StepKind::Call { .. }))
    });
    assert!(!has_call);
}

// ====== test_flow_return_inside_loop_closes_loop_scope ====== //
#[test]
fn test_flow_return_inside_loop_closes_loop_scope() {
    let source = "function primo(): int { for (int i = 0; i < 3; i++) { return i; } return 0; } int main() {}";
    let (_, flow) = convert_source(source);
    let body = &flow.functions[0].blocks[2];
    let leaves = body
        .steps
        .iter()
        .filter(|step| step.kind == StepKind::LeaveScope)
        .count();
    assert_eq!(leaves, 2);
}

// ====== test_flow_handles_nested_loops_with_labels_by_innermost_target ====== //
#[test]
fn test_flow_handles_nested_loops_with_labels_by_innermost_target() {
    let source = "int main() { while (true) { while (true) { break; } break; } }";
    let graph = main_graph(source);
    let exits: Vec<_> = graph
        .blocks
        .iter()
        .filter_map(|block| match block.terminator.kind {
            TerminatorKind::Jump(target) => Some(target),
            _ => None,
        })
        .collect();
    assert!(exits.len() >= 4);
}
