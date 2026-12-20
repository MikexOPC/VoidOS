use language_compiler::diagnostics::{Diagnostic, ErrorKind, Position, Span, render_diagnostic};
use language_compiler::lexer::lex_source;
use language_compiler::source_reader::SourceLimits;

const CATALOG_CASES: &[(ErrorKind, &str, &str)] = &[
    (
        ErrorKind::ReadFile,
        "E0001",
        "Impossibile leggere il file sorgente.",
    ),
    (
        ErrorKind::InvalidEncoding,
        "E0002",
        "Il sorgente non è UTF-8 valido.",
    ),
    (
        ErrorKind::UnknownCharacter,
        "E0003",
        "Carattere non riconosciuto dal lexer iniziale.",
    ),
    (
        ErrorKind::UnclosedComment,
        "E0004",
        "Commento di blocco non terminato.",
    ),
    (
        ErrorKind::SourceLimit,
        "E0005",
        "Limite di dimensione del sorgente superato.",
    ),
    (
        ErrorKind::LineLimit,
        "E0006",
        "Limite di lunghezza della riga superato.",
    ),
    (
        ErrorKind::TokenLimit,
        "E0007",
        "Limite del numero di token superato.",
    ),
    (
        ErrorKind::UnclosedString,
        "E0008",
        "Stringa non terminata sulla stessa riga.",
    ),
    (
        ErrorKind::NullCharacter,
        "E0009",
        "Carattere nullo nel sorgente.",
    ),
];

// ====== test_diagnostic_matches_exact_unknown_character_output ====== //
#[test]
fn test_diagnostic_matches_exact_unknown_character_output() {
    let source = "int @";
    let report = lex_source(source, SourceLimits::default());
    let actual = render_diagnostic("esempio.hpl", source, &report.diagnostics[0]);
    assert_eq!(
        actual,
        "esempio.hpl:1:5: errore[E0003]: Carattere non riconosciuto dal lexer iniziale.\nint @\n    ^\nSuggerimento: Usa i simboli della grammatica lessicale.\n"
    );
}

// ====== test_diagnostic_codes_and_messages_match_catalog ====== //
#[test]
fn test_diagnostic_codes_and_messages_match_catalog() {
    for &(kind, expected_code, expected_message) in CATALOG_CASES {
        let (actual_code, actual_message, _) = kind.describe_error();
        assert_eq!(
            (actual_code, actual_message),
            (expected_code, expected_message)
        );
    }
}

// ====== test_diagnostic_handles_unavailable_source ====== //
#[test]
fn test_diagnostic_handles_unavailable_source() {
    let span = Span::point(Position {
        byte_offset: 2,
        ..Position::default()
    });
    let diagnostic = Diagnostic::new(ErrorKind::ReadFile, span);
    assert!(render_diagnostic("assente.hpl", "", &diagnostic).contains("E0001"));
}
