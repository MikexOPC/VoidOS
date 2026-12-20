use super::super::convert_source;
use super::super::handmade::{
    INTEGER, block, load_integer, replace_main_graph_of, step, verify_error,
};
use language_compiler::diagnostics::ControlFlowError;
use language_compiler::intermediate_representation::PrimitiveType;
use language_compiler::intermediate_representation::control_flow::{
    BorrowKind, ControlFlowLimits, StepKind, TerminatorKind,
};

// ====== main_steps ====== //
fn main_steps(source: &str) -> Vec<StepKind> {
    let (program, mut flow) = convert_source(source);
    let main = program
        .functions
        .iter()
        .position(|function| function.is_entry_point)
        .expect("main presente");
    let graph = flow.functions.swap_remove(main);
    graph
        .blocks
        .into_iter()
        .flat_map(|block| block.steps)
        .map(|step| step.kind)
        .collect()
}

// ====== test_flow_converts_buffer_reads_to_moves_and_borrows ====== //
#[test]
fn test_flow_converts_buffer_reads_to_moves_and_borrows() {
    let source = "function void leggi(&buffer dati) { } function void consuma(buffer dati) { } int main() { buffer a = buffer_new(2); leggi(&a); consuma(a); }";
    let steps = main_steps(source);
    let borrows: Vec<_> = steps
        .iter()
        .filter_map(|kind| match kind {
            StepKind::BorrowBinding { kind, .. } => Some(*kind),
            _ => None,
        })
        .collect();
    let moves = steps
        .iter()
        .filter(|kind| matches!(kind, StepKind::MoveBinding { .. }))
        .count();
    assert_eq!(borrows, [BorrowKind::Shared]);
    assert_eq!(moves, 1);
}

// ====== test_flow_converts_exclusive_and_forwarded_borrows ====== //
#[test]
fn test_flow_converts_exclusive_and_forwarded_borrows() {
    let source = "function void scrivi(&let buffer dati) { buffer_set(dati, 0, u8(1)); } int main() { buffer a = buffer_new(1); scrivi(&let a); }";
    let (program, flow) = convert_source(source);
    let forwarded = flow.functions[0].blocks[0].steps.iter().any(|step| {
        matches!(
            step.kind,
            StepKind::BorrowBinding {
                kind: BorrowKind::Exclusive,
                ..
            }
        )
    });
    assert!(forwarded);
    assert_eq!(
        program.bindings[0].access,
        language_compiler::intermediate_representation::AccessMode::Exclusive
    );
}

// ====== test_flow_does_not_move_scalars_or_strings ====== //
#[test]
fn test_flow_does_not_move_scalars_or_strings() {
    let steps = main_steps("int main() { int a = 1; string t = \"x\"; int b = a; string u = t; }");
    assert!(
        !steps
            .iter()
            .any(|kind| matches!(kind, StepKind::MoveBinding { .. }))
    );
}

// ====== test_flow_verifier_distinguishes_unavailable_from_moved ====== //
#[test]
fn test_flow_verifier_distinguishes_unavailable_from_moved() {
    let source = "int main() { buffer a = buffer_new(1); }";
    let buffer = PrimitiveType::Buffer;
    let move_step = |target| step(StepKind::MoveBinding { target, binding: 0 });
    let never_declared = vec![block(
        vec![
            move_step(0),
            step(StepKind::Discard { source: 0 }),
            load_integer(1),
        ],
        TerminatorKind::Return(Some(1)),
    )];
    let case = replace_main_graph_of(source, vec![buffer, INTEGER], never_declared);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::UnavailableBinding
    );
}

// ====== test_flow_verifier_rejects_exclusive_borrow_of_const_buffer ====== //
#[test]
fn test_flow_verifier_rejects_exclusive_borrow_of_const_buffer() {
    let source = "int main() { const buffer a = buffer_new(1); }";
    let borrow = step(StepKind::BorrowBinding {
        target: 0,
        binding: 0,
        kind: BorrowKind::Exclusive,
    });
    let blocks = vec![block(vec![borrow], TerminatorKind::Return(Some(1)))];
    let case = replace_main_graph_of(source, vec![PrimitiveType::Buffer, INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::TypeMismatch
    );
}

// ====== test_flow_verifier_rejects_move_into_temporary_of_other_type ====== //
#[test]
fn test_flow_verifier_rejects_move_into_temporary_of_other_type() {
    let source = "int main() { buffer a = buffer_new(1); }";
    let move_step = step(StepKind::MoveBinding {
        target: 0,
        binding: 0,
    });
    let blocks = vec![block(vec![move_step], TerminatorKind::Return(Some(1)))];
    let case = replace_main_graph_of(source, vec![INTEGER, INTEGER], blocks);
    assert_eq!(
        verify_error(case, ControlFlowLimits::default()),
        ControlFlowError::TypeMismatch
    );
}
