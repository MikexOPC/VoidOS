use super::super::{assert_same_output, compare_engines};
use language_compiler::diagnostics::ErrorKind;
use language_compiler::runtime::RuntimeLimits;

// ====== test_flow_runs_recursion_with_return_values ====== //
#[test]
fn test_flow_runs_recursion_with_return_values() {
    let source = "function fib(int n): int { if (n < 2) { return n; } return fib(n - 1) + fib(n - 2); } int main() { print(\"%d\\n\", fib(12)); }";
    assert_same_output(source, b"", "144\n");
}

// ====== test_flow_short_circuit_skips_side_effects_of_right_operand ====== //
#[test]
fn test_flow_short_circuit_skips_side_effects_of_right_operand() {
    let source = "function dice(string testo): bool { print(\"%s\\n\", testo); return true; } int main() { if (dice(\"a\") && dice(\"b\")) { print(\"x\\n\"); } if (false && dice(\"c\")) { } if (true || dice(\"d\")) { print(\"y\\n\"); } bool e = false || dice(\"e\"); }";
    assert_same_output(source, b"", "a\nb\nx\ny\ne\n");
}

// ====== test_flow_runs_nested_loops_with_break_and_continue ====== //
#[test]
fn test_flow_runs_nested_loops_with_break_and_continue() {
    let source = "int main() { for (int i = 0; i < 4; i++) { if (i == 1) { continue; } int j = 0; while (true) { j++; if (j > i) { break; } } print(\"%d:%d \", i, j); } }";
    assert_same_output(source, b"", "0:1 2:3 3:4 ");
}

// ====== test_flow_keeps_shadowing_and_scope_lifetime ====== //
#[test]
fn test_flow_keeps_shadowing_and_scope_lifetime() {
    let source = "int numero = 10; int main() { int numero = numero + 1; { int numero = 5; print(\"%d \", numero); } for (int numero = 0; numero < 2; numero++) { print(\"%d \", numero); } print(\"%d\\n\", numero); }";
    assert_same_output(source, b"", "5 0 1 11\n");
}

// ====== test_flow_returns_exit_code_from_main ====== //
#[test]
fn test_flow_returns_exit_code_from_main() {
    for source in [
        "int main() { return 7; }",
        "int main() { return 255; }",
        "int main() { return 256; }",
        "int main() { { return 3; } }",
        "int main() { for (int i = 0; i < 9; i++) { if (i == 4) { return i; } } }",
    ] {
        compare_engines(source, b"", RuntimeLimits::default());
    }
}

// ====== test_flow_reports_runtime_errors_with_same_span ====== //
#[test]
fn test_flow_reports_runtime_errors_with_same_span() {
    for source in [
        "int main() { int zero = 0; int errore = 1 / zero; }",
        "int main() { int massimo: i16 = 32767; int errore: i16 = massimo + 1; }",
        "int main() { int errore = 2 * (3 - (4 / (1 - 1))); }",
        "function cresce(int n): int { return cresce(n + 1); } int main() { cresce(0); }",
        "int main() { print(\"%d\\n\", parse_int(\"abc\")); }",
        "int main() { int piccolo: u8 = 255; piccolo++; }",
    ] {
        let report = compare_engines(source, b"", RuntimeLimits::default());
        assert!(!report.diagnostics.is_empty(), "{source}");
        assert!(
            report.diagnostics.iter().all(|error| matches!(
                error.kind,
                ErrorKind::Runtime(_) | ErrorKind::IntegerText(_)
            )),
            "{source}: {:?}",
            report.diagnostics
        );
    }
}

// ====== test_flow_reads_input_into_destinations_and_values ====== //
#[test]
fn test_flow_reads_input_into_destinations_and_values() {
    let source = "int main() { string nome = \"\"; int eta = 0; getline(&let nome); getline(&let eta); string riga = getline(); print(\"%s %d %s\\n\", nome, eta, riga); }";
    assert_same_output(source, b"Ada\n36\ncalcolo\n", "Ada 36 calcolo\n");
    for input in [&b""[..], b"Ada\n", b"Ada\nxx\n", b"Ada\n36", b"\xff\n"] {
        compare_engines(source, input, RuntimeLimits::default());
    }
}

// ====== test_flow_keeps_destination_when_input_is_invalid ====== //
#[test]
fn test_flow_keeps_destination_when_input_is_invalid() {
    let source = "int main() { int numero = 7; getline(&let numero); print(\"%d\\n\", numero); }";
    let report = compare_engines(source, b"non numero\n", RuntimeLimits::default());
    assert!(!report.diagnostics.is_empty());
}

// ====== test_flow_runs_global_initialization_before_main ====== //
#[test]
fn test_flow_runs_global_initialization_before_main() {
    let source = "function base(): int { print(\"g \"); return 4; } int alfa = base(); int beta = alfa * 2; int main() { print(\"%d %d\\n\", alfa, beta); }";
    assert_same_output(source, b"", "g 4 8\n");
}

// ====== test_flow_discards_expression_statements_without_keeping_text ====== //
#[test]
fn test_flow_discards_expression_statements_without_keeping_text() {
    let source = "int main() { for (int i = 0; i < 50; i++) { getline(); } }";
    let input = "riga lunga abbastanza\n".repeat(60);
    for maximum_text_bytes in [0usize, 10, 22, 23, 44, 100, 10_000] {
        let limits = RuntimeLimits {
            maximum_text_bytes,
            ..RuntimeLimits::default()
        };
        compare_engines(source, input.as_bytes(), limits);
    }
}
