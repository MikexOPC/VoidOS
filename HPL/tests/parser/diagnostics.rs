use language_compiler::diagnostics::render_diagnostic;
use language_compiler::parser::{ParseLimits, parse_source};

const ERROR_CASES: &[(&str, &str, &str)] = &[
    ("function void () {}", "E0101", "Atteso un nome valido."),
    ("function nome(): {}", "E0102", "Atteso un nome di tipo."),
    (
        "int main() { return ; int valore = ; }",
        "E0103",
        "Atteso un valore o un'espressione.",
    ),
    (
        "int main() { return 0 }",
        "E0104",
        "Manca il punto e virgola.",
    ),
    (
        "function void nome {}",
        "E0105",
        "Manca la parentesi tonda di apertura.",
    ),
    (
        "int main( {}",
        "E0106",
        "Manca la parentesi tonda di chiusura.",
    ),
    (
        "int main() return 0;",
        "E0107",
        "Il blocco richiede una graffa di apertura.",
    ),
    ("int main() {", "E0108", "Il blocco non è chiuso."),
    ("int numero;", "E0109", "Manca l'assegnazione del valore."),
    (
        "function nome() {}",
        "E0110",
        "La funzione deve dichiarare il risultato.",
    ),
    (
        "return 0;",
        "E0111",
        "Attesa una dichiarazione di variabile o funzione.",
    ),
    (
        "int main() { 1; }",
        "E0112",
        "Attesa una chiamata o un incremento come istruzione.",
    ),
    (
        "int main() { leggi(&10); }",
        "E0116",
        "Un riferimento richiede & o &let seguito da una variabile.",
    ),
];

// ====== test_parser_diagnostic_messages_match_catalog ====== //
#[test]
fn test_parser_diagnostic_messages_match_catalog() {
    for &(source, code, message) in ERROR_CASES {
        let report = parse_source(source, ParseLimits::default());
        let actual = report.diagnostics[0].kind.describe_error();
        assert_eq!((actual.0, actual.1), (code, message), "{source}");
    }
}

// ====== test_parser_formats_exact_missing_semicolon_diagnostic ====== //
#[test]
fn test_parser_formats_exact_missing_semicolon_diagnostic() {
    let source = "int main() { return 0 }";
    let report = parse_source(source, ParseLimits::default());
    assert_eq!(
        render_diagnostic("esempio.hpl", source, &report.diagnostics[0]),
        "esempio.hpl:1:23: errore[E0104]: Manca il punto e virgola.\nint main() { return 0 }\n                      ^\nSuggerimento: Termina l'istruzione con ;.\n"
    );
}
