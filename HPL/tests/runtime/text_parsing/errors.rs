use super::super::execute_program;
use language_compiler::diagnostics::{IntegerTextError, SemanticError};
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_does_not_execute_text_parsing ====== //
#[test]
fn test_check_does_not_execute_text_parsing() {
    for (name, text, code) in [
        ("parse_int", "abc", "E0601"),
        ("parse_int", "3000000000", "E0602"),
        ("parse_int", "999999999999999999999x", "E0601"),
        ("parse_i16", "40000", "E0602"),
        ("parse_u8", "-1", "E0602"),
        ("parse_u8", "256", "E0602"),
    ] {
        let source = format!("int main() {{ {name}(\"{text}\"); }}");
        assert!(check_source(&source, ParseLimits::default()).is_empty());
        let report = execute_program(&source);
        assert_eq!(report.diagnostics[0].kind.describe_error().0, code);
        let span = report.diagnostics[0].span;
        assert_eq!(
            &source[span.start.byte_offset..span.end.byte_offset],
            format!("{name}(\"{text}\")")
        );
    }
}

// ====== test_text_parsing_preserves_output_before_runtime_error ====== //
#[test]
fn test_text_parsing_preserves_output_before_runtime_error() {
    let report = execute_program(r#"int main() { print("prima"); parse_int("abc"); }"#);
    assert_eq!(report.output, "prima");
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0601");
}

// ====== test_integer_text_diagnostics_match_exact_messages ====== //
#[test]
fn test_integer_text_diagnostics_match_exact_messages() {
    assert_eq!(
        IntegerTextError::InvalidFormat.describe_error(),
        (
            "E0601",
            "Il testo non rappresenta un intero decimale valido.",
            "Usa un segno facoltativo seguito da cifre ASCII, senza spazi o separatori.",
        )
    );
    assert_eq!(
        IntegerTextError::OutOfRange.describe_error(),
        (
            "E0602",
            "L'intero letto dal testo supera l'intervallo del tipo richiesto.",
            "Riduci il valore oppure usa parse_i64 per ottenere un intero più ampio.",
        )
    );
    assert_eq!(
        SemanticError::ReservedTextParserName.describe_error(),
        (
            "E0220",
            "Il nome della funzione è riservato alla lettura di interi da testo.",
            "Scegli un nome diverso da parse_int e da parse_ seguito da un tipo intero per la funzione.",
        )
    );
}
