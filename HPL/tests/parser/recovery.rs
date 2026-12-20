use language_compiler::parser::{ParseLimits, parse_source};

// ====== test_parser_reports_two_independent_errors ====== //
#[test]
fn test_parser_reports_two_independent_errors() {
    let report = parse_source(
        "int main() { int primo = ; int secondo = ; return 0; }",
        ParseLimits::default(),
    );
    assert_eq!(report.diagnostics.len(), 2);
    assert!(
        report
            .diagnostics
            .iter()
            .all(|diagnostic| diagnostic.kind.describe_error().0 == "E0103")
    );
}

// ====== test_parser_recovers_at_following_declaration ====== //
#[test]
fn test_parser_recovers_at_following_declaration() {
    let report = parse_source(
        "function senzaRisultato() {} function void valida() {}",
        ParseLimits::default(),
    );
    assert_eq!(report.diagnostics.len(), 1);
    assert_eq!(report.program.functions[0].name, "valida");
}

// ====== test_parser_does_not_cascade_from_lexical_errors ====== //
#[test]
fn test_parser_does_not_cascade_from_lexical_errors() {
    let report = parse_source("int main() { @ }", ParseLimits::default());
    assert_eq!(report.diagnostics.len(), 1);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0003");
}

// ====== test_parser_points_to_actual_end_of_file ====== //
#[test]
fn test_parser_points_to_actual_end_of_file() {
    let source = "int main() {\r\n\n";
    let report = parse_source(source, ParseLimits::default());
    let position = report.diagnostics[0].span.start;
    assert_eq!(
        (
            position.byte_offset,
            position.line_number,
            position.column_number
        ),
        (source.len(), 3, 1)
    );
}

// ====== test_parser_preserves_end_column_with_initial_bom ====== //
#[test]
fn test_parser_preserves_end_column_with_initial_bom() {
    let source = "\u{feff}int main() {";
    let report = parse_source(source, ParseLimits::default());
    assert_eq!(report.diagnostics[0].span.start.column_number, 13);
}
