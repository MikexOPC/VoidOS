use super::super::lower_program;
use language_compiler::intermediate_representation::{
    ExpressionKind, InstructionKind, IntermediateProgram,
};

// ====== test_ir_for_keeps_initializer_condition_update_and_body ====== //
#[test]
fn test_ir_for_keeps_initializer_condition_update_and_body() {
    let program = lower_program(
        "int main() { for (int indice = 0; indice < 3; indice++) { if (indice == 1) { continue; } break; } }",
    );
    let (loop_identifier, loop_kind) = program
        .instructions
        .iter()
        .enumerate()
        .find(|(_, instruction)| matches!(instruction.kind, InstructionKind::For { .. }))
        .unwrap();
    check_for_structure(&program, &loop_kind.kind);
    for instruction in &program.instructions {
        if let InstructionKind::Break(target) | InstructionKind::Continue(target) = instruction.kind
        {
            assert_eq!(target, loop_identifier);
        }
    }
}

// ====== test_ir_for_scope_is_removed_before_following_statements ====== //
#[test]
fn test_ir_for_scope_is_removed_before_following_statements() {
    let program = lower_program(
        "int main() { int indice = 9; for (int indice = 0; indice < 1; indice++) {} indice++; }",
    );
    let destinations: Vec<_> = program
        .instructions
        .iter()
        .filter_map(|instruction| match instruction.kind {
            InstructionKind::CheckedIncrement(binding) => Some(binding),
            _ => None,
        })
        .collect();
    assert_eq!(destinations, [1, 0]);
}

// ====== check_for_structure ====== //
fn check_for_structure(program: &IntermediateProgram, kind: &InstructionKind) {
    let InstructionKind::For {
        initializer,
        condition,
        update,
        body,
    } = kind
    else {
        panic!("ciclo for previsto");
    };
    assert!(matches!(
        (
            &program.instructions[*initializer].kind,
            &program.expressions[*condition].kind,
            &program.instructions[*update].kind,
            &program.instructions[*body].kind
        ),
        (
            InstructionKind::Declare { .. },
            ExpressionKind::Binary { .. },
            InstructionKind::CheckedIncrement(_),
            InstructionKind::Block(_)
        )
    ));
}
