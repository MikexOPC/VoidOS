mod for_loops;
use super::lower_program;
use language_compiler::intermediate_representation::InstructionKind;

// ====== test_ir_break_and_continue_target_innermost_loop ====== //
#[test]
fn test_ir_break_and_continue_target_innermost_loop() {
    let program =
        lower_program("int main() { while (true) { while (true) { break; } continue; } }");
    let loops: Vec<_> = program
        .instructions
        .iter()
        .enumerate()
        .filter_map(|(identifier, instruction)| {
            matches!(instruction.kind, InstructionKind::While { .. }).then_some(identifier)
        })
        .collect();
    let targets: Vec<_> = program
        .instructions
        .iter()
        .filter_map(|instruction| match instruction.kind {
            InstructionKind::Break(target) | InstructionKind::Continue(target) => Some(target),
            _ => None,
        })
        .collect();
    assert_eq!(targets, [loops[0], loops[1]]);
    assert_ne!(loops[0], loops[1]);
}

// ====== test_ir_keeps_both_branches_and_unreachable_checked_statements ====== //
#[test]
fn test_ir_keeps_both_branches_and_unreachable_checked_statements() {
    let program = lower_program(
        "function scegli(bool attivo): int { if (attivo) { return 1; } else { return 2; } int dopo = 3; } int main() {}",
    );
    assert!(program.instructions.iter().any(|instruction| matches!(
        instruction.kind,
        InstructionKind::If {
            else_branch: Some(_),
            ..
        }
    )));
    assert!(
        program
            .bindings
            .iter()
            .any(|binding| binding.name == "dopo")
    );
}

// ====== test_ir_represents_void_return_and_implicit_main_completion ====== //
#[test]
fn test_ir_represents_void_return_and_implicit_main_completion() {
    let program = lower_program("function void saluta() { return; } int main() { saluta(); }");
    assert!(
        program
            .instructions
            .iter()
            .any(|instruction| instruction.kind == InstructionKind::Return(None))
    );
    assert!(!program.functions[0].is_entry_point);
    assert!(program.functions[1].is_entry_point);
}

// ====== test_ir_can_represent_a_library_without_main ====== //
#[test]
fn test_ir_can_represent_a_library_without_main() {
    let program = lower_program("function doppio(int numero): int { return numero * 2; }");
    assert_eq!(program.functions.len(), 1);
    assert!(!program.functions[0].is_entry_point);
}
