mod calls;
mod expressions;
mod instructions;
use language_compiler::intermediate_representation::{
    BindingOwner, InstructionKind, IntermediateProgram,
};

// ====== check_program ====== //
pub(super) fn check_program(program: &IntermediateProgram) {
    for (identifier, function) in program.functions.iter().enumerate() {
        assert!(function.body < program.instructions.len());
        for &parameter in &function.parameters {
            assert!(parameter < program.bindings.len());
            assert_eq!(
                program.bindings[parameter].owner,
                BindingOwner::Parameter(identifier)
            );
        }
    }
    for &identifier in &program.global_variables {
        let InstructionKind::Declare { binding, .. } = program.instructions[identifier].kind else {
            panic!("dichiarazione globale prevista");
        };
        assert_eq!(program.bindings[binding].owner, BindingOwner::Global);
    }
    expressions::check_expressions(program);
    instructions::check_instructions(program);
}
