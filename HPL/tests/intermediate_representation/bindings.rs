use super::lower_program;
use language_compiler::integer_kind::IntegerKind;
use language_compiler::intermediate_representation::{
    BindingOwner, ExpressionKind, InstructionKind, PrimitiveType,
};

// ====== test_ir_resolves_shadowing_and_outer_initializers ====== //
#[test]
fn test_ir_resolves_shadowing_and_outer_initializers() {
    let source = "int numero = 7; function leggi(int numero): int { { int numero = numero + 1; } return numero; } int main() { int numero = numero; }";
    let program = lower_program(source);
    let references: Vec<_> = program
        .expressions
        .iter()
        .filter_map(|expression| match expression.kind {
            ExpressionKind::Load(binding) => Some(binding),
            _ => None,
        })
        .collect();
    assert_eq!(references, [1, 1, 0]);
    assert_eq!(program.bindings.len(), 4);
    assert_eq!(program.functions[0].parameters, [1]);
}

// ====== test_ir_stores_binding_type_owner_and_mutability ====== //
#[test]
fn test_ir_stores_binding_type_owner_and_mutability() {
    let source = "const int limite: i64 = 100; function void calcola(int parametro) { int copia = parametro; } int main() {}";
    let program = lower_program(source);
    assert_eq!(program.bindings[0].owner, BindingOwner::Global);
    assert!(program.bindings[0].is_constant);
    assert_eq!(
        program.bindings[0].value_type,
        PrimitiveType::Integer(IntegerKind::I64)
    );
    assert_eq!(program.bindings[1].owner, BindingOwner::Parameter(0));
    assert_eq!(program.bindings[2].owner, BindingOwner::Local(0));
    assert!(!program.bindings[2].is_constant);
}

// ====== test_ir_assignments_and_increments_use_binding_ids ====== //
#[test]
fn test_ir_assignments_and_increments_use_binding_ids() {
    let program = lower_program(
        "int main() { int numero = 0; { int numero = 1; let numero = 2; numero++; } let numero = 3; }",
    );
    let destinations: Vec<_> = program
        .instructions
        .iter()
        .filter_map(|instruction| match instruction.kind {
            InstructionKind::Store { binding, .. } | InstructionKind::CheckedIncrement(binding) => {
                Some(binding)
            }
            _ => None,
        })
        .collect();
    assert_eq!(destinations, [1, 1, 0]);
}

// ====== test_ir_input_destination_keeps_variable_identity ====== //
#[test]
fn test_ir_input_destination_keeps_variable_identity() {
    let program = lower_program(
        "int main() { int numero = 0; { int numero = 1; getline(&let numero); } getline(&let numero); }",
    );
    let destinations: Vec<_> = program
        .expressions
        .iter()
        .filter_map(|expression| match expression.kind {
            ExpressionKind::InputDestination(binding) => Some(binding),
            _ => None,
        })
        .collect();
    assert_eq!(destinations, [1, 0]);
}

// ====== test_ir_preserves_global_initialization_order ====== //
#[test]
fn test_ir_preserves_global_initialization_order() {
    let program = lower_program("int primo = 1; int secondo = primo + 2; int main() {}");
    let names: Vec<_> = program
        .global_variables
        .iter()
        .map(|&identifier| {
            let InstructionKind::Declare { binding, .. } = program.instructions[identifier].kind
            else {
                panic!("dichiarazione globale prevista");
            };
            program.bindings[binding].name.as_str()
        })
        .collect();
    assert_eq!(names, ["primo", "secondo"]);
}

// ====== test_ir_preserves_source_spans ====== //
#[test]
fn test_ir_preserves_source_spans() {
    let source = "int main() {\n    int numero = -32768;\n}";
    let program = lower_program(source);
    let span = program.expressions[0].span;
    assert_eq!(
        &source[span.start.byte_offset..span.end.byte_offset],
        "-32768"
    );
    assert_eq!(span.start.line_number, 2);
    assert_eq!(span.start.column_number, 18);
    let binding_span = program.bindings[0].span;
    assert_eq!(
        &source[binding_span.start.byte_offset..binding_span.end.byte_offset],
        "int numero = -32768;"
    );
}
