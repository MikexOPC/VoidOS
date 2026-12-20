use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_points_to_undefined_call ====== //
#[test]
fn test_check_points_to_undefined_call() {
    let errors = check_source("int main() {\n    ignota(1);\n}", ParseLimits::default());
    assert_eq!(errors[0].span.start.line_number, 2);
    assert_eq!(errors[0].span.start.column_number, 5);
    assert_eq!(errors[0].span.end.column_number, 14);
}

// ====== test_check_limits_unknown_call_errors ====== //
#[test]
fn test_check_limits_unknown_call_errors() {
    let limits = ParseLimits {
        maximum_errors: 1,
        ..ParseLimits::default()
    };
    let errors = check_source("int main() { prima(); seconda(); }", limits);
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0213");
}

// ====== test_check_limits_duplicate_function_errors ====== //
#[test]
fn test_check_limits_duplicate_function_errors() {
    let limits = ParseLimits {
        maximum_errors: 1,
        ..ParseLimits::default()
    };
    let source = "function void prova() {} function void prova() {} function void prova() {}";
    let errors = check_source(source, limits);
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0212");
}

// ====== test_check_handles_long_call_sequence ====== //
#[test]
fn test_check_handles_long_call_sequence() {
    let source = format!(
        "function void prova() {{}} int main() {{\n{} }}",
        "prova();\n".repeat(10000)
    );
    assert!(check_source(&source, ParseLimits::default()).is_empty());
}

// ====== test_check_preserves_deferred_conversion_calls ====== //
#[test]
fn test_check_preserves_deferred_conversion_calls() {
    let source = "int main() { print(\"ciao\"); int(1); i64(1); double(1); bool(true); }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_orders_independent_call_errors ====== //
#[test]
fn test_check_orders_independent_call_errors() {
    let source = "function void prova(int numero) {} int main() { ignota(); prova(); }";
    let errors = check_source(source, ParseLimits::default());
    let codes: Vec<_> = errors
        .iter()
        .map(|error| error.kind.describe_error().0)
        .collect();
    assert_eq!(codes, ["E0213", "E0214"]);
}

// ====== test_check_points_to_duplicate_function_definition ====== //
#[test]
fn test_check_points_to_duplicate_function_definition() {
    let source = "function void prova() {}\nfunction void prova() {}";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors[0].span.start.line_number, 2);
    assert_eq!(errors[0].span.start.column_number, 1);
    assert_eq!(errors[0].span.end.column_number, 25);
}

// ====== test_check_points_to_wrong_arity_call ====== //
#[test]
fn test_check_points_to_wrong_arity_call() {
    let source = "function void prova(int numero) {}\nint main() {\n    prova();\n}";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors[0].span.start.line_number, 3);
    assert_eq!(errors[0].span.start.column_number, 5);
    assert_eq!(errors[0].span.end.column_number, 12);
}
