use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{RuntimeLimits, execute_source};

// ====== test_runtime_limits_infinite_loop_steps ====== //
#[test]
fn test_runtime_limits_infinite_loop_steps() {
    let limits = RuntimeLimits {
        maximum_steps: 100,
        ..RuntimeLimits::default()
    };
    let report = execute_source(
        "int main() { while (true) {} }",
        ParseLimits::default(),
        limits,
    );
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0405");
}

// ====== test_runtime_limits_recursive_calls ====== //
#[test]
fn test_runtime_limits_recursive_calls() {
    let source = "function void ripeti() { ripeti(); } int main() { ripeti(); }";
    let limits = RuntimeLimits {
        maximum_calls: 4,
        ..RuntimeLimits::default()
    };
    assert_eq!(
        execute_source(source, ParseLimits::default(), limits).diagnostics[0]
            .kind
            .describe_error()
            .0,
        "E0406"
    );
}

// ====== test_runtime_limits_output_bytes ====== //
#[test]
fn test_runtime_limits_output_bytes() {
    let limits = RuntimeLimits {
        maximum_output_bytes: 2,
        ..RuntimeLimits::default()
    };
    let report = execute_source(
        "int main() { print(\"abc\"); }",
        ParseLimits::default(),
        limits,
    );
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
}

// ====== test_runtime_limits_active_bindings ====== //
#[test]
fn test_runtime_limits_active_bindings() {
    let limits = RuntimeLimits {
        maximum_bindings: 0,
        ..RuntimeLimits::default()
    };
    let report = execute_source(
        "int main() { int numero = 1; }",
        ParseLimits::default(),
        limits,
    );
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
}

// ====== test_runtime_limits_pending_tasks ====== //
#[test]
fn test_runtime_limits_pending_tasks() {
    let limits = RuntimeLimits {
        maximum_tasks: 0,
        ..RuntimeLimits::default()
    };
    let report = execute_source("int main() {}", ParseLimits::default(), limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
}

// ====== test_runtime_limits_value_stack ====== //
#[test]
fn test_runtime_limits_value_stack() {
    let limits = RuntimeLimits {
        maximum_values: 0,
        ..RuntimeLimits::default()
    };
    let report = execute_source("int main() {}", ParseLimits::default(), limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
}

// ====== test_runtime_releases_loop_bindings ====== //
#[test]
fn test_runtime_releases_loop_bindings() {
    let source = "int main() { for (int indice = 0; indice < 100; indice++) { int numero = indice; } print(\"ok\"); }";
    let limits = RuntimeLimits {
        maximum_bindings: 2,
        ..RuntimeLimits::default()
    };
    let report = execute_source(source, ParseLimits::default(), limits);
    assert!(report.diagnostics.is_empty());
    assert_eq!(report.output, "ok");
}

// ====== test_runtime_counts_utf8_output_in_bytes ====== //
#[test]
fn test_runtime_counts_utf8_output_in_bytes() {
    let limits = RuntimeLimits {
        maximum_output_bytes: 1,
        ..RuntimeLimits::default()
    };
    let report = execute_source(
        "int main() { print(\"è\"); }",
        ParseLimits::default(),
        limits,
    );
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
    assert!(report.output.is_empty());
}
