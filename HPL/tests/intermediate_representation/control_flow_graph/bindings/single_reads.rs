use super::super::handmade::{
    INTEGER, block, load_boolean, load_integer, replace_main_graph, step, verify_error,
    verify_valid,
};
use language_compiler::diagnostics::ControlFlowError;
use language_compiler::intermediate_representation::PrimitiveType;
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowLimits, StepKind, TerminatorKind,
};

// ====== test_flow_verifier_rejects_temporary_read_twice_in_one_block ====== //
#[test]
fn test_flow_verifier_rejects_temporary_read_twice_in_one_block() {
    let steps = vec![
        load_integer(0),
        step(StepKind::Discard { source: 0 }),
        step(StepKind::Discard { source: 0 }),
        load_integer(1),
    ];
    let blocks = vec![block(steps, TerminatorKind::Return(Some(1)))];
    let case = replace_main_graph(vec![INTEGER, INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::TemporaryReadTwice
    );
}

// ====== test_flow_verifier_rejects_temporary_read_by_step_and_terminator ====== //
#[test]
fn test_flow_verifier_rejects_temporary_read_by_step_and_terminator() {
    let steps = vec![load_integer(0), step(StepKind::Discard { source: 0 })];
    let blocks = vec![block(steps, TerminatorKind::Return(Some(0)))];
    let case = replace_main_graph(vec![INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::TemporaryReadTwice
    );
}

// ====== test_flow_verifier_rejects_reads_on_exclusive_paths_by_design ====== //
#[test]
fn test_flow_verifier_rejects_reads_on_exclusive_paths_by_design() {
    let branch = TerminatorKind::Branch {
        condition: 0,
        if_true: 1,
        if_false: 2,
    };
    let blocks = vec![
        block(vec![load_boolean(0), load_integer(1)], branch),
        block(
            vec![step(StepKind::Discard { source: 1 })],
            TerminatorKind::Jump(3),
        ),
        block(
            vec![step(StepKind::Discard { source: 1 })],
            TerminatorKind::Jump(3),
        ),
        block(vec![load_integer(2)], TerminatorKind::Return(Some(2))),
    ];
    let temporaries = vec![PrimitiveType::Boolean, INTEGER, INTEGER];
    let case = replace_main_graph(temporaries, blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::TemporaryReadTwice
    );
}

// ====== test_flow_verifier_accepts_slot_defined_twice_and_read_once ====== //
#[test]
fn test_flow_verifier_accepts_slot_defined_twice_and_read_once() {
    let branch = TerminatorKind::Branch {
        condition: 0,
        if_true: 1,
        if_false: 2,
    };
    let blocks = vec![
        block(vec![load_boolean(0)], branch),
        block(vec![load_integer(1)], TerminatorKind::Jump(3)),
        block(vec![load_integer(1)], TerminatorKind::Jump(3)),
        block(vec![], TerminatorKind::Return(Some(1))),
    ];
    verify_valid(replace_main_graph(
        vec![PrimitiveType::Boolean, INTEGER],
        blocks,
    ));
}
