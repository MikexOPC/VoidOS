use super::super::{Observation, observe_flow, observe_ir};
use language_compiler::runtime::{ExecutionReport, RuntimeLimits};
use std::fs;

const DECLARATIONS: &str = "struct Punto { int x; int y; } struct Linea { Punto a; Punto b; } struct Cont { buffer dati; int n; } \
    function somma(Punto p): int { return p.x + p.y; } \
    function void azzera(Punto p) { let p.x = 99; } \
    function void sposta(&let Linea l) { let l.b.x = 40; } \
    function void riempi(&let Cont c) { let c.n = 3; buffer_set(&let c.dati, 0, u8(7)); } \
    function crea(int x): Punto { Punto p = Punto(x, x + 1); return p; } \
    function void consuma(Cont c) { } ";

// ====== compare_ir_and_flow ====== //
fn compare_ir_and_flow(source: &str, limits: RuntimeLimits) -> ExecutionReport {
    let expected: Observation = observe_ir(source, b"", limits);
    let actual: Observation = observe_flow(source, b"", limits);
    assert_eq!(actual.report.output, expected.report.output, "{source}");
    assert_eq!(
        actual.report.diagnostics, expected.report.diagnostics,
        "{source}"
    );
    assert_eq!(
        actual.report.exit_code, expected.report.exit_code,
        "{source}"
    );
    actual.report
}

// ====== run_main ====== //
fn run_main(body: &str) -> ExecutionReport {
    let source = format!("{DECLARATIONS}int main() {{ {body} }}");
    let report = compare_ir_and_flow(&source, RuntimeLimits::default());
    assert!(
        report.diagnostics.is_empty(),
        "{body}: {:?}",
        report.diagnostics
    );
    report
}

// ====== test_structs_run_the_example_in_both_executors ====== //
#[test]
fn test_structs_run_the_example_in_both_executors() {
    let source = fs::read_to_string("examples/structs/struct_basics.hpl").expect("esempio");
    let report = compare_ir_and_flow(&source, RuntimeLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.exit_code, 11);
}

// ====== test_structs_copy_independently_when_copyable ====== //
#[test]
fn test_structs_copy_independently_when_copyable() {
    let body = "Punto p = Punto(1, 2); Punto q = p; let q.x = 9; print(\"%d %d\\n\", p.x, q.x);";
    assert_eq!(run_main(body).output, "1 9\n");
}

// ====== test_structs_pass_by_value_never_change_the_caller ====== //
#[test]
fn test_structs_pass_by_value_never_change_the_caller() {
    let body = "Punto p = Punto(1, 2); azzera(p); print(\"%d %d\\n\", p.x, somma(p));";
    assert_eq!(run_main(body).output, "1 3\n");
}

// ====== test_structs_nested_values_are_copied_on_construction ====== //
#[test]
fn test_structs_nested_values_are_copied_on_construction() {
    let body = "Punto p = Punto(1, 2); Linea l = Linea(p, p); let p.x = 7; let l.a.y = 5; \
        print(\"%d %d %d %d %d\\n\", p.x, l.a.x, l.a.y, l.b.x, l.b.y);";
    assert_eq!(run_main(body).output, "7 1 5 1 2\n");
}

// ====== test_structs_mutate_nested_fields_through_exclusive_references ====== //
#[test]
fn test_structs_mutate_nested_fields_through_exclusive_references() {
    let body = "Linea l = Linea(Punto(1, 2), Punto(3, 4)); sposta(&let l); print(\"%d %d\\n\", l.a.x, l.b.x);";
    assert_eq!(run_main(body).output, "1 40\n");
}

// ====== test_structs_return_values_from_functions ====== //
#[test]
fn test_structs_return_values_from_functions() {
    let body = "Punto r = crea(8); print(\"%d %d %d\\n\", r.x, r.y, somma(crea(1)));";
    assert_eq!(run_main(body).output, "8 9 3\n");
}

// ====== test_structs_with_buffers_share_the_buffer_through_borrows ====== //
#[test]
fn test_structs_with_buffers_share_the_buffer_through_borrows() {
    let body = "Cont c = Cont(buffer_new(4), 1); riempi(&let c); \
        print(\"%d %d\\n\", c.n, i32(buffer_get(&c.dati, 0)));";
    assert_eq!(run_main(body).output, "3 7\n");
}

// ====== test_structs_move_non_copyable_values_into_calls ====== //
#[test]
fn test_structs_move_non_copyable_values_into_calls() {
    let body = "Cont c = Cont(buffer_new(4), 1); consuma(c); let c = Cont(buffer_new(2), 5); print(\"%d\\n\", c.n);";
    assert_eq!(run_main(body).output, "5\n");
}

// ====== test_structs_release_their_buffers_when_dropped ====== //
#[test]
fn test_structs_release_their_buffers_when_dropped() {
    let body = "for (int i = 0; i < 2000; i++) { Cont c = Cont(buffer_new(1000), i); consuma(c); } print(\"fine\\n\");";
    assert_eq!(run_main(body).output, "fine\n");
}

// ====== test_structs_report_buffer_size_errors_inside_constructors ====== //
#[test]
fn test_structs_report_buffer_size_errors_inside_constructors() {
    let source = format!("{DECLARATIONS}int main() {{ Cont c = Cont(buffer_new(2000000), 1); }}");
    let report = compare_ir_and_flow(&source, RuntimeLimits::default());
    let code = report
        .diagnostics
        .first()
        .map(|error| error.kind.describe_error().0);
    assert_eq!(code, Some("E1007"));
}

// ====== test_structs_support_global_copyable_values ====== //
#[test]
fn test_structs_support_global_copyable_values() {
    let source = "struct Punto { int x; int y; } Punto origine = Punto(3, 4); \
        function void sposta() { let origine.x = 10; } \
        int main() { sposta(); print(\"%d %d\\n\", origine.x, origine.y); }";
    let report = compare_ir_and_flow(source, RuntimeLimits::default());
    assert_eq!(report.output, "10 4\n");
}

// ====== test_structs_work_inside_loops_and_branches ====== //
#[test]
fn test_structs_work_inside_loops_and_branches() {
    let body = "Punto p = Punto(0, 0); for (int i = 0; i < 5; i++) { if (i > 1) { let p.x = p.x + i; } else { let p.y = p.y + 1; } } \
        print(\"%d %d\\n\", p.x, p.y);";
    assert_eq!(run_main(body).output, "9 2\n");
}
