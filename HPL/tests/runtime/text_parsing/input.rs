use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{RuntimeLimits, StreamChannel, execute_source_with_io};
use std::io::{Cursor, sink};

const SOURCE: &str = r#"int main() { print("Quanti anni hai? "); int anni = parse_int(getline());
    print("Tra un anno avrai %d anni.\n", anni + 1); }"#;

// ====== test_numeric_input_participates_in_arithmetic ====== //
#[test]
fn test_numeric_input_participates_in_arithmetic() {
    let mut input = Cursor::new(b"20\r\n");
    let mut output = Vec::new();
    let report = execute_source_with_io(
        SOURCE,
        ParseLimits::default(),
        RuntimeLimits::default(),
        &mut StreamChannel {
            input: &mut input,
            output: &mut output,
        },
    );
    assert!(report.diagnostics.is_empty());
    assert_eq!(
        report.output,
        "Quanti anni hai? Tra un anno avrai 21 anni.\n"
    );
    assert_eq!(output, report.output.as_bytes());
}

// ====== test_numeric_input_reports_format_range_and_arithmetic_errors_separately ====== //
#[test]
fn test_numeric_input_reports_format_range_and_arithmetic_errors_separately() {
    for (text, code) in [
        ("abc\n", "E0601"),
        ("3000000000\n", "E0602"),
        ("2147483647\n", "E0403"),
    ] {
        let mut input = Cursor::new(text.as_bytes());
        let report = execute_source_with_io(
            SOURCE,
            ParseLimits::default(),
            RuntimeLimits::default(),
            &mut StreamChannel {
                input: &mut input,
                output: &mut sink(),
            },
        );
        assert_eq!(report.diagnostics[0].kind.describe_error().0, code);
        assert_eq!(report.output, "Quanti anni hai? ");
    }
}

// ====== test_numeric_parsing_preserves_text_budget_limits ====== //
#[test]
fn test_numeric_parsing_preserves_text_budget_limits() {
    let source =
        r#"int main() { for (int indice = 0; indice < 1000; indice++) { parse_int("42"); } }"#;
    let limits = RuntimeLimits {
        maximum_text_bytes: 2,
        ..RuntimeLimits::default()
    };
    let report = execute_source_with_io(
        source,
        ParseLimits::default(),
        limits,
        &mut StreamChannel {
            input: &mut std::io::empty(),
            output: &mut sink(),
        },
    );
    assert!(report.diagnostics.is_empty());
}
