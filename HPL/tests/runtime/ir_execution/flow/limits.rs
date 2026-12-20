use super::super::{compare_engines, observe_flow, observe_ir};
use language_compiler::diagnostics::{ErrorKind, RuntimeError};
use language_compiler::runtime::RuntimeLimits;

const LOOP_PROGRAM: &str = "function somma(int a, int b): int { return a + b; } int main() { int totale = 0; for (int i = 0; i < 5; i++) { let totale = somma(totale, i); } print(\"%d\\n\", totale); }";

// ====== test_flow_matches_engines_at_every_call_limit ====== //
#[test]
fn test_flow_matches_engines_at_every_call_limit() {
    let source = "function int giu(int n): int { if (n == 0) { return 0; } return giu(n - 1); } int main() { print(\"%d\\n\", giu(6)); }";
    for maximum_calls in 0..10 {
        let limits = RuntimeLimits {
            maximum_calls,
            ..RuntimeLimits::default()
        };
        compare_engines(source, b"", limits);
    }
}

// ====== test_flow_matches_engines_at_every_binding_limit ====== //
#[test]
fn test_flow_matches_engines_at_every_binding_limit() {
    for maximum_bindings in 0..14 {
        let limits = RuntimeLimits {
            maximum_bindings,
            ..RuntimeLimits::default()
        };
        compare_engines(LOOP_PROGRAM, b"", limits);
    }
}

// ====== test_flow_matches_engines_at_every_output_limit ====== //
#[test]
fn test_flow_matches_engines_at_every_output_limit() {
    let source = "int main() { for (int i = 0; i < 4; i++) { print(\"riga %d\\n\", i); } }";
    for maximum_output_bytes in 0..40 {
        let limits = RuntimeLimits {
            maximum_output_bytes,
            ..RuntimeLimits::default()
        };
        compare_engines(source, b"", limits);
    }
}

// ====== test_flow_matches_engines_at_every_text_limit ====== //
#[test]
fn test_flow_matches_engines_at_every_text_limit() {
    let source = "int main() { string a = \"uno\"; string b = a; string c = getline(); print(\"%s%s%s\\n\", a, b, c); }";
    for maximum_text_bytes in 0..24 {
        let limits = RuntimeLimits {
            maximum_text_bytes,
            ..RuntimeLimits::default()
        };
        compare_engines(source, b"quattro\n", limits);
    }
}

// ====== test_flow_matches_engines_at_every_input_line_limit ====== //
#[test]
fn test_flow_matches_engines_at_every_input_line_limit() {
    let source = "int main() { string riga = getline(); print(\"%s\\n\", riga); }";
    for maximum_input_line_bytes in 0..12 {
        let limits = RuntimeLimits {
            maximum_input_line_bytes,
            ..RuntimeLimits::default()
        };
        compare_engines(source, b"abcdef\n", limits);
    }
}

// ====== test_flow_step_limit_never_changes_results_only_stops_early ====== //
#[test]
fn test_flow_step_limit_never_changes_results_only_stops_early() {
    let unlimited = observe_flow(LOOP_PROGRAM, b"", RuntimeLimits::default());
    assert!(unlimited.report.diagnostics.is_empty());
    let mut first_success = None;
    for maximum_steps in 0..400 {
        let limits = RuntimeLimits {
            maximum_steps,
            ..RuntimeLimits::default()
        };
        let observation = observe_flow(LOOP_PROGRAM, b"", limits);
        let is_step_limit = observation
            .report
            .diagnostics
            .iter()
            .any(|error| error.kind == ErrorKind::Runtime(RuntimeError::StepLimit));
        if is_step_limit {
            assert!(first_success.is_none(), "limite {maximum_steps}");
            assert!(observation.report.output.len() <= unlimited.report.output.len());
        } else {
            first_success.get_or_insert(maximum_steps);
            assert_eq!(observation.report.output, unlimited.report.output);
        }
    }
    assert!(first_success.is_some());
}

// ====== test_flow_needs_no_more_actions_than_the_ir_executor ====== //
#[test]
fn test_flow_needs_no_more_actions_than_the_ir_executor() {
    let find_first_success =
        |observe: fn(&str, &[u8], RuntimeLimits) -> super::super::Observation| {
            (0..2000).find(|&maximum_steps| {
                let limits = RuntimeLimits {
                    maximum_steps,
                    ..RuntimeLimits::default()
                };
                observe(LOOP_PROGRAM, b"", limits)
                    .report
                    .diagnostics
                    .is_empty()
            })
        };
    let flow = find_first_success(observe_flow).expect("successo del grafo");
    let ir = find_first_success(observe_ir).expect("successo dell'IR");
    assert!(flow <= ir, "grafo {flow}, IR {ir}");
}
