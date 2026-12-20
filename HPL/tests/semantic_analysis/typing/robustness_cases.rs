use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_limits_type_errors ====== //
#[test]
fn test_check_limits_type_errors() {
    let limits = ParseLimits {
        maximum_errors: 1,
        ..ParseLimits::default()
    };
    let source = "int main() { int primo = true; bool secondo = 1; }";
    assert_eq!(check_source(source, limits).len(), 1);
}

// ====== test_check_handles_very_long_integer_literal ====== //
#[test]
fn test_check_handles_very_long_integer_literal() {
    let source = format!("int numero = {};", "9".repeat(10000));
    let errors = check_source(&source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0217");
}

// ====== test_check_suppresses_unknown_name_type_cascade ====== //
#[test]
fn test_check_suppresses_unknown_name_type_cascade() {
    let errors = check_source(
        "int main() { int numero = ignoto + 1; }",
        ParseLimits::default(),
    );
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0204");
}

// ====== test_check_suppresses_unknown_call_type_cascade ====== //
#[test]
fn test_check_suppresses_unknown_call_type_cascade() {
    let errors = check_source(
        "int main() { bool pronto = ignoto(); }",
        ParseLimits::default(),
    );
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0213");
}

// ====== test_check_preserves_types_across_shadowing ====== //
#[test]
fn test_check_preserves_types_across_shadowing() {
    let source = "int main() { int numero: i64 = 40000; { bool numero = true; let numero = false; } let numero = 40001; }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_reports_type_error_on_value_span ====== //
#[test]
fn test_check_reports_type_error_on_value_span() {
    let errors = check_source("int numero = true;", ParseLimits::default());
    assert_eq!(errors[0].span.start.column_number, 14);
    assert_eq!(errors[0].span.end.column_number, 18);
}

// ====== test_check_reports_operator_error_on_expression_span ====== //
#[test]
fn test_check_reports_operator_error_on_expression_span() {
    let errors = check_source("int numero = true + 1;", ParseLimits::default());
    assert_eq!(errors[0].span.start.column_number, 14);
    assert_eq!(errors[0].span.end.column_number, 22);
}

// ====== test_check_reports_range_error_on_literal_span ====== //
#[test]
fn test_check_reports_range_error_on_literal_span() {
    let errors = check_source("int numero = 2147483648;", ParseLimits::default());
    assert_eq!(errors[0].span.start.column_number, 14);
    assert_eq!(errors[0].span.end.column_number, 24);
}

// ====== test_check_reports_void_error_on_call_span ====== //
#[test]
fn test_check_reports_void_error_on_call_span() {
    let source = "function void saluta() {}\nint numero = saluta();";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors[0].span.start.line_number, 2);
    assert_eq!(errors[0].span.start.column_number, 14);
    assert_eq!(errors[0].span.end.column_number, 22);
}
