use super::{assert_same_output, compare_engines};
use language_compiler::runtime::RuntimeLimits;

// ====== test_ir_for_continue_updates_and_restores_scopes ====== //
#[test]
fn test_ir_for_continue_updates_and_restores_scopes() {
    let source = r#"int main() { int indice = 9; for (int indice = 0; indice < 4; indice++) {
        string temporaneo = "abcd"; if (indice == 1) { continue; } print("%d ", indice); } print("%d", indice); }"#;
    assert_same_output(source, b"", "0 2 3 9");
}

// ====== test_ir_break_and_continue_only_affect_target_loop ====== //
#[test]
fn test_ir_break_and_continue_only_affect_target_loop() {
    let source = r#"int main() { for (int esterno = 0; esterno < 3; esterno++) {
        int interno = 0; while (true) { interno++; if (interno == 1) { continue; } break; }
        print("%d ", esterno); } }"#;
    assert_same_output(source, b"", "0 1 2 ");
}

// ====== test_ir_return_discards_pending_loop_actions ====== //
#[test]
fn test_ir_return_discards_pending_loop_actions() {
    let source = r#"function calcola(): int { while (true) { for (int indice = 0; indice < 3; indice++) { return 42; } } }
        int main() { print("%d", calcola()); }"#;
    assert_same_output(source, b"", "42");
}

// ====== test_ir_short_circuit_skips_calls_and_errors ====== //
#[test]
fn test_ir_short_circuit_skips_calls_and_errors() {
    let source = r#"function effetto(): bool { print("errore"); return true; }
        int main() { if (false && effetto()) { print("errore"); } if (true || (1 / 0 == 1)) { print("ok"); } }"#;
    assert_same_output(source, b"", "ok");
}

// ====== test_ir_if_else_preserves_branch_selection ====== //
#[test]
fn test_ir_if_else_preserves_branch_selection() {
    let source = r#"int main() { if (false) { print("a"); } else if (true) { print("b"); } else { print("c"); } }"#;
    assert_same_output(source, b"", "b");
}

// ====== test_ir_reports_uninitialized_globals_before_reading_input ====== //
#[test]
fn test_ir_reports_uninitialized_globals_before_reading_input() {
    let source = "int primo = leggi(); int numero = 7; function leggi(): int { getline(&let numero); return 0; } int main() {}";
    let report = compare_engines(source, b"12\n", RuntimeLimits::default());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0408");
}
