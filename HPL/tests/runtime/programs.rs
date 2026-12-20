use super::{assert_program_output, execute_program};

// ====== test_shared_strings_remain_usable_after_copy_and_function_return ====== //
#[test]
fn test_shared_strings_remain_usable_after_copy_and_function_return() {
    let source = include_str!("../../examples/runtime/memory/shared_strings.hpl");
    let expected = include_str!("../../examples/runtime/memory/shared_strings.stdout");
    assert_eq!(
        source,
        include_str!("../end_to_end/memory/shared_strings.hpl")
    );
    assert_eq!(
        expected,
        include_str!("../end_to_end/memory/shared_strings.stdout")
    );
    assert_program_output(source, expected);
    let report = language_compiler::runtime::execute_ir_source(source, Default::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.output, expected);
    assert_eq!(report.exit_code, 0);
}

// ====== test_runtime_executes_first_versioned_program ====== //
#[test]
fn test_runtime_executes_first_versioned_program() {
    let source = include_str!("../../examples/runtime/first_program.hpl");
    assert_program_output(
        source,
        include_str!("../../examples/runtime/first_program.stdout"),
    );
}

// ====== test_runtime_evaluates_calls_left_to_right ====== //
#[test]
fn test_runtime_evaluates_calls_left_to_right() {
    let source = "function marca(int numero): int { print(\"%d\", numero); return numero; } int main() { print(\"=%d\", marca(1) + marca(2)); }";
    assert_program_output(source, "12=3");
}

// ====== test_runtime_executes_recursive_function ====== //
#[test]
fn test_runtime_executes_recursive_function() {
    let source = "function fattoriale(int numero): int { if (numero == 0) { return 1; } return numero * fattoriale(numero - 1); } int main() { print(\"%d\", fattoriale(5)); }";
    assert_program_output(source, "120");
}

// ====== test_runtime_keeps_caller_locals_private ====== //
#[test]
fn test_runtime_keeps_caller_locals_private() {
    let source = "int numero = 3; function leggi(): int { return numero; } int main() { int numero = 5; print(\"%d\", leggi()); }";
    assert_program_output(source, "3");
}

// ====== test_runtime_restores_shadowed_binding ====== //
#[test]
fn test_runtime_restores_shadowed_binding() {
    let source = "int main() { int numero = 1; { int numero = 2; print(\"%d\", numero); } print(\"%d\", numero); }";
    assert_program_output(source, "21");
}

// ====== test_runtime_rejects_unsupported_before_output ====== //
#[test]
fn test_runtime_rejects_unsupported_before_output() {
    let source = "int main() { print(\"prima\"); bool stato = bool(1); }";
    let report = execute_program(source);
    assert!(report.output.is_empty());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0402");
}

// ====== test_runtime_requires_main ====== //
#[test]
fn test_runtime_requires_main() {
    let report = execute_program("function void saluta() {}");
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0401");
}

// ====== test_runtime_returns_main_result_as_exit_code ====== //
#[test]
fn test_runtime_returns_main_result_as_exit_code() {
    let report = execute_program("int main() { return 42; }");
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.exit_code, 42);
}

// ====== test_runtime_rejects_main_result_outside_exit_code_range ====== //
#[test]
fn test_runtime_rejects_main_result_outside_exit_code_range() {
    let report = execute_program("int main() { return 300; }");
    let (code, message, suggestion) = report.diagnostics[0].kind.describe_error();
    assert_eq!(code, "E0409");
    assert_eq!(
        message,
        "Il valore restituito da main non è un codice di uscita valido."
    );
    assert_eq!(suggestion, "Restituisci da main un valore da 0 a 255.");
}

// ====== test_runtime_reports_uninitialized_global_read ====== //
#[test]
fn test_runtime_reports_uninitialized_global_read() {
    let source = "int primo = leggi(); int secondo = 1; function leggi(): int { return secondo; } int main() {}";
    let report = execute_program(source);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0408");
}

// ====== test_runtime_handles_long_flat_expression ====== //
#[test]
fn test_runtime_handles_long_flat_expression() {
    let expression = std::iter::repeat_n("1", 10000)
        .collect::<Vec<_>>()
        .join("+\n");
    let source = format!("int main() {{ int numero = {expression}; print(\"%d\", numero); }}");
    assert_program_output(&source, "10000");
}
