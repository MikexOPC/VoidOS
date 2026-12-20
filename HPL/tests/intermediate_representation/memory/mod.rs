use super::lower_program;
use language_compiler::intermediate_representation::{
    AccessMode, BuiltinFunction, CallTarget, ExpressionKind, PrimitiveType,
};

const SOURCE: &str = "function void riempi(&let buffer dati) { } function void leggi(&buffer dati) { } function void consuma(buffer dati) { } int main() { buffer a = buffer_new(2); riempi(&let a); leggi(&a); consuma(a); }";

// ====== test_ir_lowers_buffer_bindings_with_access_modes ====== //
#[test]
fn test_ir_lowers_buffer_bindings_with_access_modes() {
    let program = lower_program(SOURCE);
    let accesses: Vec<_> = program
        .bindings
        .iter()
        .map(|binding| (binding.value_type, binding.access))
        .collect();
    let buffer = PrimitiveType::Buffer;
    assert_eq!(
        accesses,
        [
            (buffer, AccessMode::Exclusive),
            (buffer, AccessMode::Shared),
            (buffer, AccessMode::Owned),
            (buffer, AccessMode::Owned),
        ]
    );
}

// ====== test_ir_lowers_borrow_arguments_and_moves ====== //
#[test]
fn test_ir_lowers_borrow_arguments_and_moves() {
    let program = lower_program(SOURCE);
    let kinds: Vec<_> = program
        .expressions
        .iter()
        .map(|expression| &expression.kind)
        .collect();
    assert!(kinds.contains(&&ExpressionKind::ExclusiveBorrow(3)));
    assert!(kinds.contains(&&ExpressionKind::SharedBorrow(3)));
    assert!(kinds.contains(&&ExpressionKind::Load(3)));
    assert!(
        !kinds
            .iter()
            .any(|kind| matches!(kind, ExpressionKind::InputDestination(_)))
    );
}

// ====== test_ir_resolves_all_buffer_builtins ====== //
#[test]
fn test_ir_resolves_all_buffer_builtins() {
    let source = "int main() { buffer a = buffer_new(2); int n = buffer_len(&a); int byte: u8 = buffer_get(&a, 0); buffer_set(&let a, 1, u8(3)); buffer b = buffer_copy(&a); }";
    let program = lower_program(source);
    let targets: Vec<_> = program
        .expressions
        .iter()
        .filter_map(|expression| match expression.kind {
            ExpressionKind::Call {
                target: CallTarget::Builtin(builtin),
                ..
            } => Some(builtin),
            _ => None,
        })
        .collect();
    for builtin in [
        BuiltinFunction::BufferNew,
        BuiltinFunction::BufferLen,
        BuiltinFunction::BufferGet,
        BuiltinFunction::BufferSet,
        BuiltinFunction::BufferCopy,
    ] {
        assert!(targets.contains(&builtin), "{builtin:?}");
    }
}

// ====== test_ir_keeps_getline_destination_for_scalars ====== //
#[test]
fn test_ir_keeps_getline_destination_for_scalars() {
    let program = lower_program("int main() { int numero = 0; getline(&let numero); }");
    assert!(
        program
            .expressions
            .iter()
            .any(|expression| matches!(expression.kind, ExpressionKind::InputDestination(_)))
    );
}
