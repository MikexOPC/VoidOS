use super::convert_source;
use language_compiler::integer_kind::IntegerKind;
use language_compiler::intermediate_representation::control_flow::{StepKind, TerminatorKind};
use language_compiler::intermediate_representation::{
    BinaryOperator, CallTarget, Constant, PrimitiveType,
};

// ====== test_flow_converts_empty_main_to_single_block_returning_zero ====== //
#[test]
fn test_flow_converts_empty_main_to_single_block_returning_zero() {
    let (_, flow) = convert_source("int main() {}");
    assert_eq!(flow.functions.len(), 1);
    let graph = &flow.functions[0];
    assert_eq!(graph.blocks.len(), 1);
    let block = &graph.blocks[0];
    assert_eq!(block.steps.len(), 1);
    assert_eq!(
        block.steps[0].kind,
        StepKind::LoadConstant {
            target: 0,
            value: Constant::Integer(0)
        }
    );
    assert_eq!(block.terminator.kind, TerminatorKind::Return(Some(0)));
    assert_eq!(
        graph.temporaries,
        [PrimitiveType::Integer(IntegerKind::I32)]
    );
}

// ====== test_flow_converts_void_function_to_return_without_value ====== //
#[test]
fn test_flow_converts_void_function_to_return_without_value() {
    let (_, flow) = convert_source("function void vuota() {} int main() {}");
    let block = &flow.functions[0].blocks[0];
    assert!(block.steps.is_empty());
    assert_eq!(block.terminator.kind, TerminatorKind::Return(None));
}

// ====== test_flow_linearizes_arguments_left_to_right_before_call ====== //
#[test]
fn test_flow_linearizes_arguments_left_to_right_before_call() {
    let source = "function sottrai(int a, int b): int { return a - b; } int main() { int risultato = sottrai(1 + 2, 10); }";
    let (_, flow) = convert_source(source);
    let steps = &flow.functions[1].blocks[0].steps;
    let kinds: Vec<_> = steps.iter().map(|step| &step.kind).collect();
    let StepKind::Call {
        origin: call_origin,
        ..
    } = kinds[4]
    else {
        panic!("chiamata prevista");
    };
    let origin = *call_origin;
    assert_eq!(
        kinds[..6],
        [
            &StepKind::LoadConstant {
                target: 0,
                value: Constant::Integer(1)
            },
            &StepKind::LoadConstant {
                target: 1,
                value: Constant::Integer(2)
            },
            &StepKind::Binary {
                target: 2,
                operator: BinaryOperator::CheckedAdd,
                left: 0,
                right: 1
            },
            &StepKind::LoadConstant {
                target: 3,
                value: Constant::Integer(10)
            },
            &StepKind::Call {
                target: 4,
                callee: CallTarget::Function(0),
                arguments: vec![2, 3],
                origin
            },
            &StepKind::DeclareBinding {
                binding: 2,
                source: 4
            },
        ]
    );
}

// ====== test_flow_closes_scopes_after_computing_returned_value ====== //
#[test]
fn test_flow_closes_scopes_after_computing_returned_value() {
    let source = "int main() { { { int valore = 7; return valore; } } }";
    let (_, flow) = convert_source(source);
    let block = &flow.functions[0].blocks[0];
    let kinds: Vec<_> = block.steps.iter().map(|step| &step.kind).collect();
    assert_eq!(
        kinds,
        [
            &StepKind::EnterScope,
            &StepKind::EnterScope,
            &StepKind::LoadConstant {
                target: 0,
                value: Constant::Integer(7)
            },
            &StepKind::DeclareBinding {
                binding: 0,
                source: 0
            },
            &StepKind::LoadBinding {
                target: 1,
                binding: 0
            },
            &StepKind::LeaveScope,
            &StepKind::LeaveScope,
        ]
    );
    assert_eq!(block.terminator.kind, TerminatorKind::Return(Some(1)));
}

// ====== test_flow_closes_nested_scopes_at_normal_block_end ====== //
#[test]
fn test_flow_closes_nested_scopes_at_normal_block_end() {
    let (_, flow) = convert_source("int main() { { { } } }");
    let kinds: Vec<_> = flow.functions[0].blocks[0]
        .steps
        .iter()
        .map(|step| &step.kind)
        .collect();
    assert_eq!(
        kinds[..4],
        [
            &StepKind::EnterScope,
            &StepKind::EnterScope,
            &StepKind::LeaveScope,
            &StepKind::LeaveScope,
        ]
    );
}

// ====== test_flow_drops_statements_after_return ====== //
#[test]
fn test_flow_drops_statements_after_return() {
    let source = "function void ferma() { return; print(\"mai\"); } int main() {}";
    let (_, flow) = convert_source(source);
    let block = &flow.functions[0].blocks[0];
    assert!(block.steps.is_empty());
    assert_eq!(block.terminator.kind, TerminatorKind::Return(None));
}

// ====== test_flow_keeps_global_initialization_separate_from_main ====== //
#[test]
fn test_flow_keeps_global_initialization_separate_from_main() {
    let (_, flow) = convert_source("int base = 3; int main() {}");
    let initialization = &flow.global_initialization.blocks[0];
    let kinds: Vec<_> = initialization.steps.iter().map(|step| &step.kind).collect();
    assert_eq!(
        kinds,
        [
            &StepKind::LoadConstant {
                target: 0,
                value: Constant::Integer(3)
            },
            &StepKind::DeclareBinding {
                binding: 0,
                source: 0
            },
        ]
    );
    assert_eq!(initialization.terminator.kind, TerminatorKind::Return(None));
}

// ====== test_flow_keeps_void_call_results_as_void_temporaries ====== //
#[test]
fn test_flow_keeps_void_call_results_as_void_temporaries() {
    let (_, flow) = convert_source("int main() { print(\"ciao\"); }");
    let graph = &flow.functions[0];
    assert_eq!(graph.temporaries[1], PrimitiveType::Void);
}

// ====== test_flow_is_deterministic_for_same_program ====== //
#[test]
fn test_flow_is_deterministic_for_same_program() {
    let source = "int base = 3; function dupla(int n): int { return n * 2; } int main() { int a = dupla(base) + 1; { let a = a + 1; } }";
    assert_eq!(convert_source(source).1, convert_source(source).1);
}

// ====== test_flow_converts_getline_destination_to_binding_read ====== //
#[test]
fn test_flow_converts_getline_destination_to_binding_read() {
    let source = "int main() { int numero = 0; getline(&let numero); }";
    let (_, flow) = convert_source(source);
    let kinds: Vec<_> = flow.functions[0].blocks[0]
        .steps
        .iter()
        .map(|step| &step.kind)
        .collect();
    assert_eq!(
        kinds[2..4],
        [
            &StepKind::ReadIntoBinding {
                target: 1,
                binding: 0
            },
            &StepKind::Discard { source: 1 }
        ]
    );
}

// ====== test_flow_discards_value_of_expression_statements ====== //
#[test]
fn test_flow_discards_value_of_expression_statements() {
    let (_, flow) = convert_source("int main() { getline(); }");
    let kinds: Vec<_> = flow.functions[0].blocks[0]
        .steps
        .iter()
        .map(|step| &step.kind)
        .collect();
    assert!(matches!(kinds[0], StepKind::Call { target: 0, .. }));
    assert_eq!(kinds[1], &StepKind::Discard { source: 0 });
}
