use super::super::convert_source;
use super::super::handmade::{
    INTEGER, block, load_boolean, load_integer, replace_main_graph_of, step, verify_error,
    verify_valid,
};
use language_compiler::diagnostics::ControlFlowError;
use language_compiler::intermediate_representation::PrimitiveType;
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowGraph, ControlFlowLimits, Step, StepKind, TerminatorKind, verify_control_flow,
};

const SOURCE: &str = "int main() { int primo = 1; int secondo = 2; }";

// ====== declare ====== //
fn declare(binding: usize, source: usize) -> Step {
    step(StepKind::DeclareBinding { binding, source })
}

// ====== load ====== //
fn load(binding: usize, target: usize) -> Step {
    step(StepKind::LoadBinding { target, binding })
}

// ====== test_flow_availability_rejects_load_of_never_declared_binding ====== //
#[test]
fn test_flow_availability_rejects_load_of_never_declared_binding() {
    let blocks = vec![block(vec![load(0, 0)], TerminatorKind::Return(Some(0)))];
    let case = replace_main_graph_of(SOURCE, vec![INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::UnavailableBinding
    );
}

// ====== test_flow_availability_accepts_load_after_declaration ====== //
#[test]
fn test_flow_availability_accepts_load_after_declaration() {
    let steps = vec![load_integer(0), declare(0, 0), load(0, 1)];
    let blocks = vec![block(steps, TerminatorKind::Return(Some(1)))];
    verify_valid(replace_main_graph_of(
        SOURCE,
        vec![INTEGER, INTEGER],
        blocks,
    ));
}

// ====== test_flow_availability_rejects_load_after_scope_ends ====== //
#[test]
fn test_flow_availability_rejects_load_after_scope_ends() {
    let steps = vec![
        step(StepKind::EnterScope),
        load_integer(0),
        declare(0, 0),
        step(StepKind::LeaveScope),
        load(0, 1),
    ];
    let blocks = vec![block(steps, TerminatorKind::Return(Some(1)))];
    let case = replace_main_graph_of(SOURCE, vec![INTEGER, INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::UnavailableBinding
    );
}

// ====== test_flow_availability_keeps_outer_binding_when_inner_scope_ends ====== //
#[test]
fn test_flow_availability_keeps_outer_binding_when_inner_scope_ends() {
    let steps = vec![
        load_integer(0),
        declare(0, 0),
        step(StepKind::EnterScope),
        load_integer(1),
        declare(1, 1),
        step(StepKind::LeaveScope),
        load(0, 2),
    ];
    let blocks = vec![block(steps, TerminatorKind::Return(Some(2)))];
    verify_valid(replace_main_graph_of(
        SOURCE,
        vec![INTEGER, INTEGER, INTEGER],
        blocks,
    ));
}

// ====== branch_blocks ====== //
fn branch_blocks(
    else_steps: Vec<Step>,
) -> Vec<language_compiler::intermediate_representation::control_flow::Block> {
    vec![
        block(
            vec![load_boolean(0)],
            TerminatorKind::Branch {
                condition: 0,
                if_true: 1,
                if_false: 2,
            },
        ),
        block(
            vec![load_integer(1), declare(0, 1)],
            TerminatorKind::Jump(3),
        ),
        block(else_steps, TerminatorKind::Jump(3)),
        block(vec![load(0, 2)], TerminatorKind::Return(Some(2))),
    ]
}

// ====== test_flow_availability_rejects_binding_declared_on_one_branch_only ====== //
#[test]
fn test_flow_availability_rejects_binding_declared_on_one_branch_only() {
    let temporaries = vec![PrimitiveType::Boolean, INTEGER, INTEGER];
    let case = replace_main_graph_of(SOURCE, temporaries, branch_blocks(Vec::new()));
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::UnavailableBinding
    );
}

// ====== test_flow_availability_accepts_binding_declared_on_both_branches ====== //
#[test]
fn test_flow_availability_accepts_binding_declared_on_both_branches() {
    let temporaries = vec![PrimitiveType::Boolean, INTEGER, INTEGER, INTEGER];
    let else_steps = vec![load_integer(3), declare(0, 3)];
    verify_valid(replace_main_graph_of(
        SOURCE,
        temporaries,
        branch_blocks(else_steps),
    ));
}

// ====== test_flow_availability_rejects_declaration_of_available_binding ====== //
#[test]
fn test_flow_availability_rejects_declaration_of_available_binding() {
    let steps = vec![
        load_integer(0),
        declare(0, 0),
        load_integer(1),
        declare(0, 1),
    ];
    let blocks = vec![block(steps, TerminatorKind::Return(Some(2)))];
    let mut steps_with_result = blocks;
    steps_with_result[0].steps.push(load_integer(2));
    let case = replace_main_graph_of(SOURCE, vec![INTEGER; 3], steps_with_result);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::DuplicateDeclaration
    );
}

// ====== test_flow_availability_rejects_store_increment_and_input_of_missing_binding ====== //
#[test]
fn test_flow_availability_rejects_store_increment_and_input_of_missing_binding() {
    let kinds = [
        StepKind::StoreBinding {
            binding: 0,
            source: 0,
        },
        StepKind::IncrementBinding { binding: 0 },
        StepKind::ReadIntoBinding {
            target: 2,
            binding: 0,
        },
    ];
    for kind in kinds {
        let steps = vec![load_integer(0), step(kind), load_integer(1)];
        let blocks = vec![block(steps, TerminatorKind::Return(Some(1)))];
        let temporaries = vec![INTEGER, INTEGER, PrimitiveType::Void];
        let case = replace_main_graph_of(SOURCE, temporaries, blocks);
        assert_eq!(
            verify_error(case, ControlFlowLimits::default()),
            ControlFlowError::UnavailableBinding
        );
    }
}

// ====== test_flow_availability_rejects_global_read_before_declaration ====== //
#[test]
fn test_flow_availability_rejects_global_read_before_declaration() {
    let (program, mut flow) = convert_source("int base = 5; int main() {}");
    let steps = vec![load(0, 0), step(StepKind::Discard { source: 0 })];
    flow.global_initialization = ControlFlowGraph {
        temporaries: vec![INTEGER],
        blocks: vec![block(steps, TerminatorKind::Return(None))],
    };
    let error = verify_control_flow(&program, &flow, ControlFlowLimits::default())
        .expect_err("lettura prima della dichiarazione");
    assert_eq!(
        error.kind,
        language_compiler::diagnostics::ErrorKind::ControlFlow(
            ControlFlowError::UnavailableBinding
        )
    );
}

// ====== test_flow_availability_limits_analysis_cells ====== //
#[test]
fn test_flow_availability_limits_analysis_cells() {
    let steps = vec![load_integer(0), declare(0, 0)];
    let blocks = vec![
        block(steps, TerminatorKind::Jump(1)),
        block(vec![load_integer(1)], TerminatorKind::Return(Some(1))),
    ];
    let limits = ControlFlowLimits {
        maximum_analysis_cells: 1,
        ..ControlFlowLimits::default()
    };
    let case = replace_main_graph_of(SOURCE, vec![INTEGER, INTEGER], blocks);
    assert_eq!(verify_error(case, limits), ControlFlowError::LimitExceeded);
}
