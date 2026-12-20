use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;
#[path = "semantic_analysis/memory/buffer_cases.rs"]
mod buffer_cases;
#[path = "semantic_analysis/typing/compatibility_cases.rs"]
mod compatibility_cases;
#[path = "semantic_analysis/function_call_cases.rs"]
mod function_call_cases;
#[path = "semantic_analysis/function_call_robustness.rs"]
mod function_call_robustness;
#[path = "semantic_analysis/typing/literal_cases.rs"]
mod literal_cases;
#[path = "semantic_analysis/typing/operator_cases.rs"]
mod operator_cases;
#[path = "semantic_analysis/memory/reference_cases.rs"]
mod reference_cases;
#[path = "semantic_analysis/return_cases.rs"]
mod return_cases;
#[path = "semantic_analysis/return_path_cases.rs"]
mod return_path_cases;
#[path = "semantic_analysis/return_path_robustness.rs"]
mod return_path_robustness;
#[path = "semantic_analysis/memory/struct_cases.rs"]
mod struct_cases;
#[path = "semantic_analysis/typing/robustness_cases.rs"]
mod typing_robustness_cases;

// ====== test_check_reports_duplicate_main ====== //
#[test]
fn test_check_reports_duplicate_main() {
    let diagnostics = check_source("int main() {} int main() {}", ParseLimits::default());
    assert_eq!(diagnostics.len(), 1);
    assert_eq!(diagnostics[0].kind.describe_error().0, "E0201");
    assert_eq!(
        diagnostics[0].kind.describe_error().1,
        "Il programma dichiara più di un int main."
    );
    assert_eq!(diagnostics[0].span.start.column_number, 15);
}

// ====== test_check_reports_invalid_loop_exits ====== //
#[test]
fn test_check_reports_invalid_loop_exits() {
    let diagnostics = check_source("int main() { break; continue; }", ParseLimits::default());
    let descriptions: Vec<_> = diagnostics
        .iter()
        .map(|diagnostic| diagnostic.kind.describe_error())
        .collect();
    assert_eq!(descriptions[0].0, "E0202");
    assert_eq!(descriptions[0].1, "break è usato fuori da un ciclo.");
    assert_eq!(descriptions[1].0, "E0203");
    assert_eq!(descriptions[1].1, "continue è usato fuori da un ciclo.");
}

// ====== test_check_accepts_nested_loop_exits ====== //
#[test]
fn test_check_accepts_nested_loop_exits() {
    let source = "int main() { while (true) { if (false) { break; } else { continue; } } for (int indice = 0; indice < 5; indice++) { break; } }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_does_not_share_loop_context_between_functions ====== //
#[test]
fn test_check_does_not_share_loop_context_between_functions() {
    let source = "int main() { while (true) { break; } } function void altra() { continue; }";
    let diagnostics = check_source(source, ParseLimits::default());
    assert_eq!(diagnostics.len(), 1);
    assert_eq!(diagnostics[0].kind.describe_error().0, "E0203");
}

// ====== test_check_limits_errors_and_preserves_parser_diagnostics ====== //
#[test]
fn test_check_limits_errors_and_preserves_parser_diagnostics() {
    let limits = ParseLimits {
        maximum_errors: 1,
        ..ParseLimits::default()
    };
    assert_eq!(
        check_source("int main() { break; continue; }", limits).len(),
        1
    );
    assert_eq!(
        check_source("int main() { return 0 }", limits)[0]
            .kind
            .describe_error()
            .0,
        "E0104"
    );
}
