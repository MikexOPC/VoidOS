use super::super::{Observation, observe_flow, observe_ir};
use language_compiler::diagnostics::{ErrorKind, RuntimeError};
use language_compiler::runtime::{ExecutionReport, RuntimeLimits};
use std::fs;

const HELPERS: &str = "function void consuma(buffer dati) { } function void riempi(&let buffer dati, int valore: u8) { for (int i = 0; i < buffer_len(dati); i++) { buffer_set(dati, i, valore); } } function somma(&buffer dati): int { int totale = 0; for (int i = 0; i < buffer_len(dati); i++) { let totale = totale + i32(buffer_get(dati, i)); } return totale; } function crea(int n): buffer { buffer nuovo = buffer_new(n); return nuovo; } ";

// ====== compare_ir_and_flow ====== //
fn compare_ir_and_flow(source: &str, input: &[u8], limits: RuntimeLimits) -> ExecutionReport {
    let expected: Observation = observe_ir(source, input, limits);
    let actual: Observation = observe_flow(source, input, limits);
    assert_eq!(actual.report.output, expected.report.output, "{source}");
    assert_eq!(
        actual.report.diagnostics, expected.report.diagnostics,
        "{source}"
    );
    assert_eq!(
        actual.report.exit_code, expected.report.exit_code,
        "{source}"
    );
    assert_eq!(actual.consumed, expected.consumed, "{source}");
    actual.report
}

// ====== run_main ====== //
fn run_main(body: &str, limits: RuntimeLimits) -> ExecutionReport {
    let source = format!("{HELPERS}int main() {{ {body} }}");
    compare_ir_and_flow(&source, b"", limits)
}

// ====== error_code_of ====== //
fn error_code_of(report: &ExecutionReport) -> &'static str {
    match report.diagnostics.first().map(|error| error.kind) {
        Some(ErrorKind::Runtime(error)) => error.describe_error().0,
        other => panic!("errore runtime atteso: {other:?}"),
    }
}

// ====== test_buffers_run_the_ownership_example_in_both_executors ====== //
#[test]
fn test_buffers_run_the_ownership_example_in_both_executors() {
    let source = fs::read_to_string("examples/ownership/buffer_basics.hpl").expect("esempio");
    let report = compare_ir_and_flow(&source, b"", RuntimeLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.output, "28\n28 28\n");
}

// ====== test_buffers_start_zeroed_and_copy_independently ====== //
#[test]
fn test_buffers_start_zeroed_and_copy_independently() {
    let body = "buffer a = buffer_new(3); print(\"%d \", i32(buffer_get(&a, 2))); riempi(&let a, u8(5)); buffer b = buffer_copy(&a); riempi(&let a, u8(9)); print(\"%d %d %d\\n\", somma(&a), somma(&b), buffer_len(&b));";
    let report = run_main(body, RuntimeLimits::default());
    assert_eq!(report.output, "0 27 15 3\n");
}

// ====== test_buffers_support_zero_size_and_byte_extremes ====== //
#[test]
fn test_buffers_support_zero_size_and_byte_extremes() {
    let body = "buffer vuoto = buffer_new(0); buffer b = buffer_new(2); buffer_set(&let b, 0, u8(255)); buffer_set(&let b, 1, u8(0)); print(\"%d %d %d\\n\", buffer_len(&vuoto), i32(buffer_get(&b, 0)), i32(buffer_get(&b, 1)));";
    let report = run_main(body, RuntimeLimits::default());
    assert_eq!(report.output, "0 255 0\n");
}

// ====== test_buffers_report_index_errors_at_the_call ====== //
#[test]
fn test_buffers_report_index_errors_at_the_call() {
    for body in [
        "buffer a = buffer_new(2); int b: u8 = buffer_get(&a, 2);",
        "buffer a = buffer_new(2); int b: u8 = buffer_get(&a, -1);",
        "buffer a = buffer_new(2); buffer_set(&let a, 5, u8(1));",
        "buffer a = buffer_new(0); int b: u8 = buffer_get(&a, 0);",
    ] {
        let report = run_main(body, RuntimeLimits::default());
        assert_eq!(error_code_of(&report), "E1006", "{body}");
    }
}

// ====== test_buffers_report_size_errors ====== //
#[test]
fn test_buffers_report_size_errors() {
    let limits = RuntimeLimits {
        maximum_buffer_bytes: 8,
        ..RuntimeLimits::default()
    };
    for body in [
        "buffer a = buffer_new(-1);",
        "buffer a = buffer_new(9);",
        "buffer a = buffer_new(8); buffer b = buffer_copy(&a);",
        "buffer a = buffer_new(5); buffer b = buffer_new(4);",
    ] {
        assert_eq!(error_code_of(&run_main(body, limits)), "E1007", "{body}");
    }
    let accepted = run_main("buffer a = buffer_new(8);", limits);
    assert!(accepted.diagnostics.is_empty());
}

// ====== test_buffers_release_quota_when_scopes_end_or_values_are_dropped ====== //
#[test]
fn test_buffers_release_quota_when_scopes_end_or_values_are_dropped() {
    let limits = RuntimeLimits {
        maximum_buffer_bytes: 8,
        ..RuntimeLimits::default()
    };
    let bodies = [
        "for (int i = 0; i < 50; i++) { buffer a = buffer_new(8); }",
        "for (int i = 0; i < 50; i++) { consuma(buffer_new(8)); }",
        "for (int i = 0; i < 50; i++) { buffer a = buffer_new(8); if (i > 3) { break; } }",
        "buffer a = buffer_new(8); consuma(a); buffer b = buffer_new(8); consuma(b);",
    ];
    for body in bodies {
        let report = run_main(body, limits);
        assert!(
            report.diagnostics.is_empty(),
            "{body}: {:?}",
            report.diagnostics
        );
    }
}

// ====== test_buffers_keep_old_value_alive_until_reassignment_finishes ====== //
#[test]
fn test_buffers_keep_old_value_alive_until_reassignment_finishes() {
    let limits = RuntimeLimits {
        maximum_buffer_bytes: 8,
        ..RuntimeLimits::default()
    };
    let report = run_main("buffer a = buffer_new(8); let a = buffer_new(8);", limits);
    assert_eq!(error_code_of(&report), "E1007");
}

// ====== test_buffers_share_mutations_through_exclusive_references ====== //
#[test]
fn test_buffers_share_mutations_through_exclusive_references() {
    let body = "buffer a = buffer_new(4); riempi(&let a, u8(3)); riempi(&let a, u8(4)); print(\"%d\\n\", somma(&a)); buffer b = crea(2); riempi(&let b, u8(1)); print(\"%d\\n\", somma(&b));";
    let report = run_main(body, RuntimeLimits::default());
    assert_eq!(report.output, "16\n2\n");
}

// ====== test_buffers_are_swept_equally_by_every_limit ====== //
#[test]
fn test_buffers_are_swept_equally_by_every_limit() {
    let body = "buffer a = buffer_new(4); buffer b = buffer_copy(&a); riempi(&let b, u8(2)); buffer c = crea(3); consuma(a); print(\"%d\\n\", somma(&b));";
    for maximum_buffer_bytes in 0..16 {
        let limits = RuntimeLimits {
            maximum_buffer_bytes,
            ..RuntimeLimits::default()
        };
        run_main(body, limits);
    }
    for maximum_bindings in 0..12 {
        let limits = RuntimeLimits {
            maximum_bindings,
            ..RuntimeLimits::default()
        };
        run_main(body, limits);
    }
    for maximum_calls in 0..6 {
        let limits = RuntimeLimits {
            maximum_calls,
            ..RuntimeLimits::default()
        };
        run_main(body, limits);
    }
}

// ====== test_buffers_handle_recursion_and_returned_values ====== //
#[test]
fn test_buffers_handle_recursion_and_returned_values() {
    let source = "function passa(buffer dati, int n): buffer { if (n == 0) { return dati; } return passa(dati, n - 1); } function void cresce(&let buffer dati, int n) { if (n > 0) { buffer_set(dati, 0, u8(n)); cresce(dati, n - 1); } } int main() { buffer a = passa(buffer_new(2), 5); cresce(&let a, 4); print(\"%d\\n\", i32(buffer_get(&a, 0))); }";
    let report = compare_ir_and_flow(source, b"", RuntimeLimits::default());
    assert_eq!(report.output, "1\n");
}

// ====== test_buffers_stop_cleanly_on_runtime_errors_with_live_values ====== //
#[test]
fn test_buffers_stop_cleanly_on_runtime_errors_with_live_values() {
    let body = "buffer a = buffer_new(4); buffer b = buffer_copy(&a); print(\"prima\\n\"); int x: u8 = buffer_get(&a, 9); print(\"mai\\n\");";
    let report = run_main(body, RuntimeLimits::default());
    assert_eq!(report.output, "prima\n");
    assert!(matches!(
        report.diagnostics[0].kind,
        ErrorKind::Runtime(RuntimeError::BufferIndex)
    ));
}
