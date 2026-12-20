use super::execute_input;
use language_compiler::diagnostics::{ParserError, SemanticError};
use language_compiler::parser::ParseLimits;
use language_compiler::runtime::RuntimeLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_typed_input_parser_diagnostic_is_exact ====== //
#[test]
fn test_typed_input_parser_diagnostic_is_exact() {
    assert_eq!(
        ParserError::MutableAccess.describe_error(),
        (
            "E0115",
            "L'accesso modificabile richiede &let seguito da una variabile.",
            "Usa &let nome come destinazione di getline.",
        )
    );
}

// ====== test_typed_input_semantic_diagnostics_are_exact ====== //
#[test]
fn test_typed_input_semantic_diagnostics_are_exact() {
    assert_eq!(
        SemanticError::InputDestination.describe_error(),
        (
            "E0221",
            "getline richiede una destinazione modificabile.",
            "Usa getline(&let nome) oppure getline() per ottenere una stringa.",
        )
    );
    assert_eq!(
        SemanticError::InputDestinationType.describe_error(),
        (
            "E0222",
            "Il tipo della destinazione non è supportato da getline.",
            "Usa una variabile string oppure di un tipo intero.",
        )
    );
    assert_eq!(
        SemanticError::MutableAccessContext.describe_error(),
        (
            "E0223",
            "Il riferimento è consentito soltanto come destinazione di getline o dove il parametro è un riferimento.",
            "Passa un valore alle altre funzioni e usa & o &let soltanto con getline e con parametri riferimento.",
        )
    );
}

// ====== test_typed_input_errors_point_to_destination ====== //
#[test]
fn test_typed_input_errors_point_to_destination() {
    for (call, code, marked) in [
        ("getline(&numero)", "E0221", "&numero"),
        ("getline(numero)", "E0221", "numero"),
        ("getline(&let attivo)", "E0222", "&let attivo"),
        ("print(\"%d\", &let numero)", "E0223", "&let numero"),
    ] {
        let source = format!("int main() {{ int numero = 0; bool attivo = true;\n    {call}; }}");
        let diagnostics = check_source(&source, ParseLimits::default());
        let diagnostic = diagnostics
            .iter()
            .find(|error| error.kind.describe_error().0 == code)
            .unwrap();
        let start = source.rfind(marked).unwrap();
        assert_eq!(diagnostic.span.start.byte_offset, start);
        assert_eq!(diagnostic.span.end.byte_offset, start + marked.len());
        assert_eq!(diagnostic.span.start.line_number, 2);
        assert_eq!(
            diagnostic.span.start.column_number,
            start - source.find('\n').unwrap()
        );
    }
}

// ====== test_typed_input_numeric_errors_keep_call_span_and_prior_output ====== //
#[test]
fn test_typed_input_numeric_errors_keep_call_span_and_prior_output() {
    let source = "int main() { int numero: i16 = 7; print(\"prima\");\n    getline(&let numero); }";
    for (input, code) in [
        ("abc\n", "E0601"),
        ("40000\n", "E0602"),
        ("999999999999999999999x\n", "E0601"),
        (" 12\n", "E0601"),
        ("1.5\n", "E0601"),
    ] {
        let report = execute_input(source, input.as_bytes(), RuntimeLimits::default());
        assert_eq!(report.output, "prima");
        assert_eq!(report.diagnostics.len(), 1);
        let diagnostic = &report.diagnostics[0];
        assert_eq!(diagnostic.kind.describe_error().0, code);
        assert_eq!(diagnostic.span.start.line_number, 2);
        assert_eq!(diagnostic.span.start.column_number, 5);
        assert_eq!(
            &source[diagnostic.span.start.byte_offset..diagnostic.span.end.byte_offset],
            "getline(&let numero)"
        );
    }
}

// ====== test_typed_input_reports_eof_encoding_and_line_limits ====== //
#[test]
fn test_typed_input_reports_eof_encoding_and_line_limits() {
    let source = "int main() { string nome = \"\"; getline(&let nome); }";
    for (input, code) in [
        (b"".as_slice(), "E0501"),
        (b"\xff\n", "E0502"),
        (b"12345\n", "E0504"),
    ] {
        let limits = RuntimeLimits {
            maximum_input_line_bytes: 4,
            ..RuntimeLimits::default()
        };
        let report = execute_input(source, input, limits);
        assert_eq!(report.diagnostics[0].kind.describe_error().0, code);
    }
}
