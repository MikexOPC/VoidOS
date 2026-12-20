use super::{assert_input_output, execute_input};
use language_compiler::runtime::RuntimeLimits;

// ====== test_getline_removes_only_line_terminators ====== //
#[test]
fn test_getline_removes_only_line_terminators() {
    for (input, expected) in [
        ("Ada\n", "Ada"),
        ("Ada\r\n", "Ada"),
        ("\n", ""),
        ("\r\n", ""),
        ("Ada", "Ada"),
        ("Ada\r", "Ada\r"),
        ("  Ada  \n", "  Ada  "),
        ("è漢字\n", "è漢字"),
        ("\0\n", "\0"),
    ] {
        assert_input_output(
            r#"int main() { print("%s", getline()); }"#,
            input.as_bytes(),
            expected,
        );
    }
}

// ====== test_getline_reads_one_line_per_call ====== //
#[test]
fn test_getline_reads_one_line_per_call() {
    let source = r#"int main() { string prima = getline(); string seconda = getline();
        print("%s/%s", prima, seconda); }"#;
    assert_input_output(source, b"Ada\nBerta", "Ada/Berta");
}

// ====== test_getline_eof_is_distinct_from_an_empty_line ====== //
#[test]
fn test_getline_eof_is_distinct_from_an_empty_line() {
    let report = execute_input("int main() { getline(); }", b"", RuntimeLimits::default());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0501");
    assert_input_output(r#"int main() { print("[%s]", getline()); }"#, b"\n", "[]");
}

// ====== test_getline_reports_invalid_utf8 ====== //
#[test]
fn test_getline_reports_invalid_utf8() {
    let report = execute_input(
        "int main() { getline(); }",
        b"\xff\n",
        RuntimeLimits::default(),
    );
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0502");
}

// ====== test_getline_error_preserves_prior_output ====== //
#[test]
fn test_getline_error_preserves_prior_output() {
    let report = execute_input(
        r#"int main() { print("Nome? "); getline(); }"#,
        b"",
        RuntimeLimits::default(),
    );
    assert_eq!(report.output, "Nome? ");
    let span = report.diagnostics[0].span;
    assert_eq!((span.start.line_number, span.start.column_number), (1, 31));
    assert_eq!(
        span.end.byte_offset - span.start.byte_offset,
        "getline()".len()
    );
}

// ====== test_static_errors_prevent_input_and_output ====== //
#[test]
fn test_static_errors_prevent_input_and_output() {
    let report = execute_input(
        r#"int main() { print("prompt"); string nome = 1; getline(); }"#,
        b"",
        RuntimeLimits::default(),
    );
    assert!(report.output.is_empty());
    assert!(
        !report
            .diagnostics
            .iter()
            .any(|error| error.kind.describe_error().0 == "E0501")
    );
}

// ====== test_legacy_execution_uses_empty_input ====== //
#[test]
fn test_legacy_execution_uses_empty_input() {
    let report = super::super::execute_program("int main() { getline(); }");
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0501");
}
