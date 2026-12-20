use super::{assert_same_output, compare_engines};
use language_compiler::runtime::RuntimeLimits;

const EXAMPLES: &[(&str, &[u8])] = &[
    (
        include_str!("../../../examples/runtime/first_program.hpl"),
        b"".as_slice(),
    ),
    (
        include_str!("../../../examples/runtime/interactive_program.hpl"),
        b"Ada\n",
    ),
    (
        include_str!("../../../examples/runtime/conversions/integer_conversions.hpl"),
        b"",
    ),
    (
        include_str!("../../../examples/runtime/numeric_input/age_program.hpl"),
        b"20\n",
    ),
    (
        include_str!("../../../examples/runtime/typed_input/double_program.hpl"),
        b"12\n",
    ),
    (
        include_str!("../../../examples/intermediate_representation/function_sum.hpl"),
        b"",
    ),
    (
        include_str!("../../../examples/runtime/integer_kinds/integer_kinds.hpl"),
        b"",
    ),
];

// ====== test_ir_executes_existing_examples_like_ast ====== //
#[test]
fn test_ir_executes_existing_examples_like_ast() {
    for &(source, input) in EXAMPLES {
        let report = compare_engines(source, input, RuntimeLimits::default());
        assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    }
}

// ====== test_ir_keeps_recursive_calls_in_separate_frames ====== //
#[test]
fn test_ir_keeps_recursive_calls_in_separate_frames() {
    let source = r#"function somma(int numero): int { if (numero == 0) { return 0; } return numero + somma(numero - 1); }
        int main() { print("%d", somma(20)); }"#;
    assert_same_output(source, b"", "210");
}

// ====== test_ir_evaluates_arguments_and_operands_left_to_right ====== //
#[test]
fn test_ir_evaluates_arguments_and_operands_left_to_right() {
    let source = r#"int contatore = 0; function prossimo(): int { contatore++; print("%d", contatore); return contatore; }
        function somma(int primo, int secondo): int { return primo + secondo; }
        int main() { print("=%d", somma(prossimo(), prossimo()) + prossimo()); }"#;
    assert_same_output(source, b"", "123=6");
}

// ====== test_ir_resolves_shadowing_without_accessing_caller_locals ====== //
#[test]
fn test_ir_resolves_shadowing_without_accessing_caller_locals() {
    let source = r#"int numero = 7; function leggi(): int { return numero; }
        int main() { int numero = 9; { int numero = numero + 1; print("%d ", numero); } print("%d %d", numero, leggi()); }"#;
    assert_same_output(source, b"", "10 9 7");
}

// ====== test_ir_matches_main_completion_and_missing_entry_errors ====== //
#[test]
fn test_ir_matches_main_completion_and_missing_entry_errors() {
    for source in [
        "int main() {}",
        "int main() { return 0; }",
        "int main() { return 1; }",
        "function void saluta() {}",
        "",
    ] {
        compare_engines(source, b"", RuntimeLimits::default());
    }
}

// ====== test_ir_matches_ast_exit_code_of_main ====== //
#[test]
fn test_ir_matches_ast_exit_code_of_main() {
    for (source, expected) in [
        ("int main() {}", 0),
        ("int main() { return 0; }", 0),
        ("int main() { return 3; }", 3),
        ("int main() { return 255; }", 255),
    ] {
        let report = compare_engines(source, b"", RuntimeLimits::default());
        assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
        assert_eq!(report.exit_code, expected, "{source}");
    }
}

// ====== test_ir_matches_ast_rejection_of_invalid_exit_code ====== //
#[test]
fn test_ir_matches_ast_rejection_of_invalid_exit_code() {
    for source in ["int main() { return 256; }", "int main() { return -1; }"] {
        let report = compare_engines(source, b"", RuntimeLimits::default());
        assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0409");
        assert_eq!(report.exit_code, 0);
    }
}

// ====== test_ir_preserves_static_errors_without_effects ====== //
#[test]
fn test_ir_preserves_static_errors_without_effects() {
    for source in [
        "int main() { print(\"prima\"); assente++; }",
        "int main() { int numero = ; }",
        "int main() { const int numero = 0; getline(&let numero); }",
    ] {
        let report = compare_engines(source, b"12\n", RuntimeLimits::default());
        assert!(report.output.is_empty());
        assert!(!report.diagnostics.is_empty());
    }
}
