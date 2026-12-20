use super::{assert_program_output, execute_program};
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_runtime_prints_literals_and_percent ====== //
#[test]
fn test_runtime_prints_literals_and_percent() {
    assert_program_output(
        "int main() { print(\"%s %% %d\\n\", \"HPL\", 42); }",
        "HPL % 42\n",
    );
}

// ====== test_runtime_print_has_no_implicit_newline ====== //
#[test]
fn test_runtime_print_has_no_implicit_newline() {
    assert_program_output("int main() { print(\"a\"); print(\"b\"); }", "ab");
}

// ====== test_check_reports_invalid_print_forms ====== //
#[test]
fn test_check_reports_invalid_print_forms() {
    for (call, code) in [
        ("print(\"%q\");", "E0302"),
        ("print(\"%d\");", "E0303"),
        ("print(\"%d\", true);", "E0304"),
        ("print();", "E0305"),
        ("print(\"\\t\");", "E0301"),
    ] {
        let source = format!("int main() {{ {call} }}");
        let errors = check_source(&source, ParseLimits::default());
        assert_eq!(errors.len(), 1);
        assert_eq!(errors[0].kind.describe_error().0, code);
    }
}

// ====== test_runtime_emits_nothing_for_static_errors ====== //
#[test]
fn test_runtime_emits_nothing_for_static_errors() {
    let report = execute_program("int main() { print(\"prima\"); int numero = true; }");
    assert!(report.output.is_empty());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0215");
}

// ====== test_runtime_keeps_output_before_runtime_error ====== //
#[test]
fn test_runtime_keeps_output_before_runtime_error() {
    let source = "int main() { print(\"prima\"); int numero = 1 / 0; }";
    let report = execute_program(source);
    assert_eq!(report.output, "prima");
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0404");
}

// ====== test_runtime_decodes_quotes_backslashes_and_unicode ====== //
#[test]
fn test_runtime_decodes_quotes_backslashes_and_unicode() {
    let source = r#"int main() { print("apice: \" barra: \\ %s", "è"); }"#;
    assert_program_output(source, "apice: \" barra: \\ è");
}
