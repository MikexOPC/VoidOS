use super::main_graph;
use language_compiler::intermediate_representation::Constant;
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowGraph, StepKind, TerminatorKind,
};

// ====== has_call ====== //
fn has_call(graph: &ControlFlowGraph, block: usize) -> bool {
    graph.blocks[block]
        .steps
        .iter()
        .any(|step| matches!(step.kind, StepKind::Call { .. }))
}

// ====== test_flow_and_skips_right_operand_when_left_is_false ====== //
#[test]
fn test_flow_and_skips_right_operand_when_left_is_false() {
    let source = "function prova(): bool { return true; } int main() { bool a = true; bool b = a && prova(); }";
    let graph = main_graph(source);
    assert!(matches!(
        graph.blocks[0].terminator.kind,
        TerminatorKind::Branch {
            if_true: 1,
            if_false: 2,
            ..
        }
    ));
    assert!(!has_call(&graph, 0));
    assert!(has_call(&graph, 1));
    assert!(!has_call(&graph, 2));
    assert_eq!(graph.blocks[1].terminator.kind, TerminatorKind::Jump(3));
    assert_eq!(graph.blocks[2].terminator.kind, TerminatorKind::Jump(3));
}

// ====== test_flow_and_short_path_defines_false ====== //
#[test]
fn test_flow_and_short_path_defines_false() {
    let graph = main_graph("int main() { bool a = true; bool b = a && false; }");
    assert!(matches!(
        graph.blocks[2].steps[0].kind,
        StepKind::LoadConstant {
            value: Constant::Boolean(false),
            ..
        }
    ));
}

// ====== test_flow_or_short_path_defines_true_and_inverts_branch ====== //
#[test]
fn test_flow_or_short_path_defines_true_and_inverts_branch() {
    let graph = main_graph("int main() { bool a = true; bool b = a || false; }");
    assert!(matches!(
        graph.blocks[0].terminator.kind,
        TerminatorKind::Branch {
            if_true: 2,
            if_false: 1,
            ..
        }
    ));
    assert!(matches!(
        graph.blocks[2].steps[0].kind,
        StepKind::LoadConstant {
            value: Constant::Boolean(true),
            ..
        }
    ));
}

// ====== test_flow_right_operand_copies_into_shared_result_slot ====== //
#[test]
fn test_flow_right_operand_copies_into_shared_result_slot() {
    let graph = main_graph("int main() { bool a = true; bool b = a && false; }");
    let copy_target = graph.blocks[1]
        .steps
        .iter()
        .find_map(|step| match step.kind {
            StepKind::Copy { target, .. } => Some(target),
            _ => None,
        });
    let short_target = match graph.blocks[2].steps[0].kind {
        StepKind::LoadConstant { target, .. } => Some(target),
        _ => None,
    };
    assert!(copy_target.is_some());
    assert_eq!(copy_target, short_target);
}

// ====== test_flow_chains_nested_short_circuits_in_conditions ====== //
#[test]
fn test_flow_chains_nested_short_circuits_in_conditions() {
    let source = "int main() { bool a = true; bool b = false; if (a && (b || a) && !b) { } }";
    let source = source.replace("&& !b", "&& a");
    let graph = main_graph(&source);
    assert!(graph.blocks.len() > 8);
}

// ====== test_flow_evaluates_short_circuit_inside_loop_condition ====== //
#[test]
fn test_flow_evaluates_short_circuit_inside_loop_condition() {
    let source = "int main() { int i = 0; while (i < 3 && i != 2) { i++; } }";
    let graph = main_graph(source);
    assert!(matches!(
        graph.blocks[1].terminator.kind,
        TerminatorKind::Branch { .. }
    ));
    assert!(graph.blocks.len() > 6);
}
