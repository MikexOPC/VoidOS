use super::convert_source;
use super::handmade::{
    INTEGER, block, load_boolean, load_integer, replace_main_graph, step, verify_error,
    verify_valid,
};
use language_compiler::diagnostics::ControlFlowError;
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowLimits, StepKind, TerminatorKind, verify_control_flow,
};
use language_compiler::intermediate_representation::{CallTarget, PrimitiveType};

// ====== test_flow_verifier_rejects_jump_to_missing_block ====== //
#[test]
fn test_flow_verifier_rejects_jump_to_missing_block() {
    let case = replace_main_graph(vec![], vec![block(vec![], TerminatorKind::Jump(5))]);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::InvalidReference
    );
}

// ====== test_flow_verifier_rejects_graph_without_blocks ====== //
#[test]
fn test_flow_verifier_rejects_graph_without_blocks() {
    let case = replace_main_graph(vec![], vec![]);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::InvalidReference
    );
}

// ====== test_flow_verifier_rejects_missing_temporary_and_binding_and_function ====== //
#[test]
fn test_flow_verifier_rejects_missing_temporary_and_binding_and_function() {
    let missing_temporary = vec![block(vec![], TerminatorKind::Return(Some(9)))];
    let missing_binding = vec![block(
        vec![
            load_integer(0),
            step(StepKind::DeclareBinding {
                binding: 99,
                source: 0,
            }),
        ],
        TerminatorKind::Return(Some(0)),
    )];
    let missing_function = vec![block(
        vec![step(StepKind::Call {
            target: 0,
            callee: CallTarget::Function(99),
            arguments: vec![],
            origin: 0,
        })],
        TerminatorKind::Return(Some(0)),
    )];
    for blocks in [missing_temporary, missing_binding, missing_function] {
        let case = replace_main_graph(vec![INTEGER], blocks);
        assert_eq!(
            verify_error(case, ControlFlowLimits::default()),
            ControlFlowError::InvalidReference
        );
    }
}

// ====== test_flow_verifier_rejects_function_count_mismatch ====== //
#[test]
fn test_flow_verifier_rejects_function_count_mismatch() {
    let (program, mut flow) = convert_source("int main() {}");
    flow.functions.clear();
    assert_eq!(
        verify_error((program, flow), ControlFlowLimits::default()),
        ControlFlowError::InvalidReference
    );
}

// ====== test_flow_verifier_rejects_incompatible_types ====== //
#[test]
fn test_flow_verifier_rejects_incompatible_types() {
    let wrong_return = replace_main_graph(
        vec![PrimitiveType::Boolean],
        vec![block(
            vec![load_boolean(0)],
            TerminatorKind::Return(Some(0)),
        )],
    );
    let wrong_constant = replace_main_graph(
        vec![PrimitiveType::Boolean],
        vec![block(
            vec![load_integer(0)],
            TerminatorKind::Return(Some(0)),
        )],
    );
    let missing_value =
        replace_main_graph(vec![], vec![block(vec![], TerminatorKind::Return(None))]);
    let wrong_condition = replace_main_graph(
        vec![INTEGER],
        vec![block(
            vec![load_integer(0)],
            TerminatorKind::Branch {
                condition: 0,
                if_true: 0,
                if_false: 0,
            },
        )],
    );
    for case in [wrong_return, wrong_constant, missing_value, wrong_condition] {
        assert_eq!(
            verify_error(case, ControlFlowLimits::default()),
            ControlFlowError::TypeMismatch
        );
    }
}

// ====== test_flow_verifier_rejects_call_with_wrong_arity_and_const_store ====== //
#[test]
fn test_flow_verifier_rejects_call_with_wrong_arity_and_const_store() {
    let source = "const int fisso = 1; function dupla(int n): int { return n; } int main() {}";
    let (program, mut flow) = convert_source(source);
    flow.functions[1].blocks[0] = block(
        vec![step(StepKind::Call {
            target: 0,
            callee: CallTarget::Function(0),
            arguments: vec![],
            origin: 0,
        })],
        TerminatorKind::Return(Some(0)),
    );
    flow.functions[1].temporaries = vec![INTEGER];
    assert_eq!(
        verify_error((program, flow), ControlFlowLimits::default()),
        ControlFlowError::TypeMismatch
    );
    let (program, mut flow) = convert_source(source);
    flow.functions[1].blocks[0] = block(
        vec![
            load_integer(0),
            step(StepKind::StoreBinding {
                binding: 0,
                source: 0,
            }),
        ],
        TerminatorKind::Return(Some(0)),
    );
    flow.functions[1].temporaries = vec![INTEGER];
    assert_eq!(
        verify_error((program, flow), ControlFlowLimits::default()),
        ControlFlowError::TypeMismatch
    );
}

// ====== test_flow_verifier_rejects_use_before_definition_in_straight_line ====== //
#[test]
fn test_flow_verifier_rejects_use_before_definition_in_straight_line() {
    let case = replace_main_graph(
        vec![INTEGER],
        vec![block(vec![], TerminatorKind::Return(Some(0)))],
    );
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::UseBeforeDefinition
    );
}

// ====== test_flow_verifier_rejects_temporary_defined_on_one_path_only ====== //
#[test]
fn test_flow_verifier_rejects_temporary_defined_on_one_path_only() {
    let blocks = vec![
        block(
            vec![load_boolean(0)],
            TerminatorKind::Branch {
                condition: 0,
                if_true: 1,
                if_false: 2,
            },
        ),
        block(vec![load_integer(1)], TerminatorKind::Jump(3)),
        block(vec![], TerminatorKind::Jump(3)),
        block(vec![], TerminatorKind::Return(Some(1))),
    ];
    let case = replace_main_graph(vec![PrimitiveType::Boolean, INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::UseBeforeDefinition
    );
}

// ====== test_flow_verifier_accepts_temporary_defined_on_both_paths ====== //
#[test]
fn test_flow_verifier_accepts_temporary_defined_on_both_paths() {
    let blocks = vec![
        block(
            vec![load_boolean(0)],
            TerminatorKind::Branch {
                condition: 0,
                if_true: 1,
                if_false: 2,
            },
        ),
        block(vec![load_integer(1)], TerminatorKind::Jump(3)),
        block(vec![load_integer(1)], TerminatorKind::Jump(3)),
        block(vec![], TerminatorKind::Return(Some(1))),
    ];
    verify_valid(replace_main_graph(
        vec![PrimitiveType::Boolean, INTEGER],
        blocks,
    ));
}

// ====== test_flow_verifier_accepts_loop_with_blocks_out_of_order ====== //
#[test]
fn test_flow_verifier_accepts_loop_with_blocks_out_of_order() {
    let blocks = vec![
        block(vec![], TerminatorKind::Jump(2)),
        block(vec![load_integer(1)], TerminatorKind::Return(Some(1))),
        block(
            vec![load_boolean(0)],
            TerminatorKind::Branch {
                condition: 0,
                if_true: 2,
                if_false: 1,
            },
        ),
    ];
    verify_valid(replace_main_graph(
        vec![PrimitiveType::Boolean, INTEGER],
        blocks,
    ));
}

// ====== test_flow_verifier_rejects_loop_using_value_defined_only_in_body ====== //
#[test]
fn test_flow_verifier_rejects_loop_using_value_defined_only_in_body() {
    let blocks = vec![
        block(vec![load_boolean(0)], TerminatorKind::Jump(1)),
        block(
            vec![],
            TerminatorKind::Branch {
                condition: 0,
                if_true: 2,
                if_false: 3,
            },
        ),
        block(vec![load_integer(1)], TerminatorKind::Jump(1)),
        block(vec![], TerminatorKind::Return(Some(1))),
    ];
    let case = replace_main_graph(vec![PrimitiveType::Boolean, INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::UseBeforeDefinition
    );
}

// ====== test_flow_verifier_ignores_unreachable_blocks ====== //
#[test]
fn test_flow_verifier_ignores_unreachable_blocks() {
    let blocks = vec![
        block(vec![load_integer(0)], TerminatorKind::Return(Some(0))),
        block(vec![], TerminatorKind::Return(Some(0))),
    ];
    verify_valid(replace_main_graph(vec![INTEGER], blocks));
}

// ====== test_flow_verifier_rejects_unbalanced_scopes ====== //
#[test]
fn test_flow_verifier_rejects_unbalanced_scopes() {
    let leave_without_enter = vec![block(
        vec![step(StepKind::LeaveScope), load_integer(0)],
        TerminatorKind::Return(Some(0)),
    )];
    let return_with_open_scope = vec![block(
        vec![step(StepKind::EnterScope), load_integer(0)],
        TerminatorKind::Return(Some(0)),
    )];
    for blocks in [leave_without_enter, return_with_open_scope] {
        let case = replace_main_graph(vec![INTEGER], blocks);
        assert_eq!(
            verify_error(case, ControlFlowLimits::default()),
            ControlFlowError::ScopeMismatch
        );
    }
}

// ====== test_flow_verifier_rejects_merge_with_different_scope_depth ====== //
#[test]
fn test_flow_verifier_rejects_merge_with_different_scope_depth() {
    let blocks = vec![
        block(
            vec![load_boolean(0)],
            TerminatorKind::Branch {
                condition: 0,
                if_true: 1,
                if_false: 2,
            },
        ),
        block(vec![step(StepKind::EnterScope)], TerminatorKind::Jump(3)),
        block(vec![], TerminatorKind::Jump(3)),
        block(vec![load_integer(1)], TerminatorKind::Return(Some(1))),
    ];
    let case = replace_main_graph(vec![PrimitiveType::Boolean, INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::ScopeMismatch
    );
}

// ====== test_flow_verifier_limits_analysis_cells ====== //
#[test]
fn test_flow_verifier_limits_analysis_cells() {
    let blocks = vec![
        block(vec![load_integer(0)], TerminatorKind::Jump(1)),
        block(vec![], TerminatorKind::Return(Some(0))),
    ];
    let limits = ControlFlowLimits {
        maximum_analysis_cells: 0,
        ..ControlFlowLimits::default()
    };
    let case = replace_main_graph(vec![INTEGER], blocks);
    assert_eq!(verify_error(case, limits), ControlFlowError::LimitExceeded);
}

// ====== test_flow_verifier_accepts_valid_programs_from_conversion ====== //
#[test]
fn test_flow_verifier_accepts_valid_programs_from_conversion() {
    for source in [
        "int main() {}",
        "string testo = \"a\"; int main() { print(\"x\"); }",
        "function dupla(int n): int { return n * 2; } int main() { int a = dupla(2); let a = -a; a++; return a; }",
        "int main() { bool uguali = 1 == 1; string riga = getline(); return 0; }",
    ] {
        convert_source(source);
    }
}

// ====== test_flow_verifier_accepts_unreachable_terminator ====== //
#[test]
fn test_flow_verifier_accepts_unreachable_terminator() {
    let blocks = vec![block(vec![], TerminatorKind::Unreachable)];
    verify_valid(replace_main_graph(vec![], blocks));
}

// ====== test_flow_verifier_rejects_copy_between_different_types ====== //
#[test]
fn test_flow_verifier_rejects_copy_between_different_types() {
    let blocks = vec![block(
        vec![
            load_boolean(0),
            step(StepKind::Copy {
                target: 1,
                source: 0,
            }),
        ],
        TerminatorKind::Return(Some(1)),
    )];
    let case = replace_main_graph(vec![PrimitiveType::Boolean, INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::TypeMismatch
    );
}

// ====== test_flow_verifier_rejects_copy_from_undefined_source ====== //
#[test]
fn test_flow_verifier_rejects_copy_from_undefined_source() {
    let blocks = vec![block(
        vec![step(StepKind::Copy {
            target: 1,
            source: 0,
        })],
        TerminatorKind::Return(Some(1)),
    )];
    let case = replace_main_graph(vec![INTEGER, INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::UseBeforeDefinition
    );
}

// ====== test_flow_verifier_skips_dataflow_when_every_use_is_local ====== //
#[test]
fn test_flow_verifier_skips_dataflow_when_every_use_is_local() {
    let blocks = vec![block(
        vec![load_integer(0)],
        TerminatorKind::Return(Some(0)),
    )];
    let limits = ControlFlowLimits {
        maximum_analysis_cells: 0,
        ..ControlFlowLimits::default()
    };
    let (program, flow) = replace_main_graph(vec![INTEGER], blocks);
    assert!(verify_control_flow(&program, &flow, limits).is_ok());
}
