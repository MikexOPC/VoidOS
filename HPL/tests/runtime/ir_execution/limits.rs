use super::compare_engines;
use language_compiler::runtime::{IrExecutionLimits, RuntimeLimits, execute_ir_source};

// ====== test_ir_step_limits_match_ast_at_each_action_boundary ====== //
#[test]
fn test_ir_step_limits_match_ast_at_each_action_boundary() {
    let source = r#"function somma(int primo, int secondo): int { return primo + secondo; }
        int main() { int numero = -2; for (int indice = 0; indice < 3; indice++) {
        if (indice == 1) { continue; } let numero = somma(numero, indice); } print("%d", numero); }"#;
    for maximum_steps in 0..150 {
        compare_engines(
            source,
            b"",
            RuntimeLimits {
                maximum_steps,
                ..RuntimeLimits::default()
            },
        );
    }
}

// ====== test_ir_binding_value_task_and_call_quotas_match_ast ====== //
#[test]
fn test_ir_binding_value_task_and_call_quotas_match_ast() {
    let source = r#"int globale = 1; function calcola(int numero): int { if (numero == 0) { return globale; } return numero + calcola(numero - 1); }
        int main() { int risultato = calcola(3); print("%d", risultato); }"#;
    for maximum in 0..16 {
        for limits in [
            RuntimeLimits {
                maximum_bindings: maximum,
                ..RuntimeLimits::default()
            },
            RuntimeLimits {
                maximum_values: maximum,
                ..RuntimeLimits::default()
            },
            RuntimeLimits {
                maximum_tasks: maximum,
                ..RuntimeLimits::default()
            },
            RuntimeLimits {
                maximum_calls: maximum,
                ..RuntimeLimits::default()
            },
        ] {
            compare_engines(source, b"", limits);
        }
    }
}

// ====== test_ir_text_input_and_output_quotas_match_ast ====== //
#[test]
fn test_ir_text_input_and_output_quotas_match_ast() {
    let source = r#"int main() { string nome = "abcd"; getline(&let nome); print("[%s]", nome); }"#;
    for maximum in 0..14 {
        for limits in [
            RuntimeLimits {
                maximum_text_bytes: maximum,
                ..RuntimeLimits::default()
            },
            RuntimeLimits {
                maximum_input_line_bytes: maximum,
                ..RuntimeLimits::default()
            },
            RuntimeLimits {
                maximum_output_bytes: maximum,
                ..RuntimeLimits::default()
            },
        ] {
            compare_engines(source, b"wxyz\r\n", limits);
        }
    }
}

// ====== test_ir_releases_scope_text_across_break_continue_and_return ====== //
#[test]
fn test_ir_releases_scope_text_across_break_continue_and_return() {
    let source = r#"function copia(): string { string testo = "abcd"; return testo; }
        int main() { for (int indice = 0; indice < 3; indice++) { string nome = copia(); if (indice == 1) { continue; } }
        while (true) { string nome = "wxyz"; break; } string finale = "fine"; print("%s", finale); }"#;
    let report = compare_engines(
        source,
        b"",
        RuntimeLimits {
            maximum_text_bytes: 8,
            ..RuntimeLimits::default()
        },
    );
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.output, "fine");
}

// ====== test_ir_lowering_limit_prevents_all_effects ====== //
#[test]
fn test_ir_lowering_limit_prevents_all_effects() {
    let mut limits = IrExecutionLimits::default();
    limits.lowering.maximum_nodes = 0;
    let report = execute_ir_source("int main() { print(\"mai\"); }", limits);
    assert!(report.output.is_empty());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0702");
}

// ====== test_ir_handles_deep_calls_and_long_flat_expressions_without_host_recursion ====== //
#[test]
fn test_ir_handles_deep_calls_and_long_flat_expressions_without_host_recursion() {
    let expression = vec!["1"; 10000].join(" +\n");
    let source = format!("int main() {{ print(\"%d\", {expression}); }}");
    compare_engines(&source, b"", RuntimeLimits::default());
    let source =
        "function ricorri(int numero): int { return ricorri(numero); } int main() { ricorri(1); }";
    let report = compare_engines(source, b"", RuntimeLimits::default());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0406");
}
