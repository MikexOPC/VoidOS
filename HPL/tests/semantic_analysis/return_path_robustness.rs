use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_points_to_incomplete_function_body ====== //
#[test]
fn test_check_points_to_incomplete_function_body() {
    let errors = check_source("function numero(): int {\n}", ParseLimits::default());
    assert_eq!(errors[0].span.start.line_number, 1);
    assert_eq!(errors[0].span.start.column_number, 24);
    assert_eq!(errors[0].span.end.line_number, 2);
    assert_eq!(errors[0].span.end.column_number, 2);
}

// ====== test_check_limits_incomplete_function_errors ====== //
#[test]
fn test_check_limits_incomplete_function_errors() {
    let limits = ParseLimits {
        maximum_errors: 1,
        ..ParseLimits::default()
    };
    let errors = check_source(
        "function primo(): int {} function secondo(): int {}",
        limits,
    );
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0211");
}

// ====== test_check_handles_long_return_path_block ====== //
#[test]
fn test_check_handles_long_return_path_block() {
    let body = (0..10000)
        .map(|index| format!("int numero{index} = 1;\n"))
        .collect::<String>();
    let source = format!("function numero(): int {{\n{body}return 1; }}");
    assert!(check_source(&source, ParseLimits::default()).is_empty());
}

// ====== test_check_tracks_reachable_breaks_across_branches ====== //
#[test]
fn test_check_tracks_reachable_breaks_across_branches() {
    let cases = [
        ("if (pronto) { break; } else { return 1; }", true),
        ("if (pronto) { return 1; } else { continue; } break;", false),
        ("while (false) { break; }", false),
        ("if (pronto) { break; } continue;", true),
    ];
    for (body, has_missing_return) in cases {
        let source = format!("function attesa(bool pronto): int {{ while (true) {{ {body} }} }}");
        let errors = check_source(&source, ParseLimits::default());
        assert_eq!(!errors.is_empty(), has_missing_return);
    }
}

// ====== test_check_requires_return_for_non_literal_truth ====== //
#[test]
fn test_check_requires_return_for_non_literal_truth() {
    let source = "function attesa(): int { while (1 == 1) {} }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0211");
}
