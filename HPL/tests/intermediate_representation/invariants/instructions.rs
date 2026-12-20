use language_compiler::intermediate_representation::{
    InstructionKind, IntermediateProgram, PrimitiveType,
};

// ====== check_instructions ====== //
pub(super) fn check_instructions(program: &IntermediateProgram) {
    for instruction in &program.instructions {
        match &instruction.kind {
            InstructionKind::Declare {
                binding,
                initializer,
            } => {
                assert_eq!(
                    program.bindings[*binding].value_type,
                    program.expressions[*initializer].value_type
                );
            }
            InstructionKind::Store { binding, value } => {
                assert!(!program.bindings[*binding].is_constant);
                assert_eq!(
                    program.bindings[*binding].value_type,
                    program.expressions[*value].value_type
                );
            }
            InstructionKind::CheckedIncrement(binding) => {
                assert!(!program.bindings[*binding].is_constant);
                assert!(matches!(
                    program.bindings[*binding].value_type,
                    PrimitiveType::Integer(_)
                ));
            }
            _ => check_control_instruction(program, &instruction.kind),
        }
    }
}

// ====== check_control_instruction ====== //
fn check_control_instruction(program: &IntermediateProgram, kind: &InstructionKind) {
    match kind {
        InstructionKind::Evaluate(expression) | InstructionKind::Return(Some(expression)) => {
            assert!(*expression < program.expressions.len())
        }
        InstructionKind::Break(target) | InstructionKind::Continue(target) => {
            assert!(matches!(
                program.instructions[*target].kind,
                InstructionKind::While { .. } | InstructionKind::For { .. }
            ));
        }
        InstructionKind::Block(children) => assert!(
            children
                .iter()
                .all(|&child| child < program.instructions.len())
        ),
        _ => check_branch_instruction(program, kind),
    }
}

// ====== check_branch_instruction ====== //
fn check_branch_instruction(program: &IntermediateProgram, kind: &InstructionKind) {
    match kind {
        InstructionKind::If {
            condition,
            then_block,
            else_branch,
        } => {
            check_condition(program, *condition);
            assert!(*then_block < program.instructions.len());
            assert!(else_branch.is_none_or(|branch| branch < program.instructions.len()));
        }
        InstructionKind::While { condition, body } => {
            check_condition(program, *condition);
            assert!(*body < program.instructions.len());
        }
        InstructionKind::For {
            initializer,
            condition,
            update,
            body,
        } => {
            check_condition(program, *condition);
            check_instruction_ids(program, &[*initializer, *update, *body]);
        }
        _ => {}
    }
}

// ====== check_instruction_ids ====== //
fn check_instruction_ids(program: &IntermediateProgram, identifiers: &[usize]) {
    assert!(
        identifiers
            .iter()
            .all(|&child| child < program.instructions.len())
    );
}

// ====== check_condition ====== //
fn check_condition(program: &IntermediateProgram, condition: usize) {
    assert_eq!(
        program.expressions[condition].value_type,
        PrimitiveType::Boolean
    );
}
