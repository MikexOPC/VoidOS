use language_compiler::diagnostics::{Diagnostic, SemanticError};
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

const DECLARATIONS: &str = "function void riempi(&let buffer dati, int valore: u8) { } function somma(&buffer dati): int { return 0; } function void copia(&let buffer destinazione, &buffer origine) { } ";

// ====== check_main ====== //
fn check_main(body: &str) -> Vec<Diagnostic> {
    let source = format!("{DECLARATIONS}int main() {{ {body} }}");
    check_source(&source, ParseLimits::default())
}

// ====== codes_of ====== //
fn codes_of(diagnostics: &[Diagnostic]) -> Vec<&'static str> {
    diagnostics
        .iter()
        .map(|error| error.kind.describe_error().0)
        .collect()
}

// ====== test_check_accepts_valid_reference_calls ====== //
#[test]
fn test_check_accepts_valid_reference_calls() {
    let body = "buffer dati = buffer_new(4); riempi(&let dati, u8(7)); int totale = somma(&dati); copia(&let dati, &dati);";
    let codes = codes_of(&check_main(body));
    assert_eq!(codes, ["E1002"]);
    let valid = "buffer a = buffer_new(2); buffer b = buffer_new(2); copia(&let a, &b); int totale = somma(&a) + somma(&b);";
    assert!(check_main(valid).is_empty());
}

// ====== test_check_reports_conflicting_borrows_at_the_later_argument ====== //
#[test]
fn test_check_reports_conflicting_borrows_at_the_later_argument() {
    let body = "buffer a = buffer_new(2); copia(&let a, &a);";
    let source = format!("{DECLARATIONS}int main() {{ {body} }}");
    let diagnostics = check_source(&source, ParseLimits::default());
    assert_eq!(codes_of(&diagnostics), ["E1002"]);
    let span = diagnostics[0].span;
    assert_eq!(&source[span.start.byte_offset..span.end.byte_offset], "&a");
}

// ====== test_check_allows_several_shared_borrows_of_one_variable ====== //
#[test]
fn test_check_allows_several_shared_borrows_of_one_variable() {
    let source = "function void leggi(&buffer primo, &buffer secondo) { } int main() { buffer a = buffer_new(1); leggi(&a, &a); }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_rejects_arguments_that_do_not_match_parameter_access ====== //
#[test]
fn test_check_rejects_arguments_that_do_not_match_parameter_access() {
    for body in [
        "buffer a = buffer_new(1); riempi(a, u8(1));",
        "buffer a = buffer_new(1); riempi(&a, u8(1));",
        "buffer a = buffer_new(1); int totale = somma(a);",
        "buffer a = buffer_new(1); int totale = somma(&let a);",
    ] {
        assert_eq!(codes_of(&check_main(body)), ["E1009"], "{body}");
    }
}

// ====== test_check_rejects_references_given_to_value_parameters ====== //
#[test]
fn test_check_rejects_references_given_to_value_parameters() {
    let source = "function void leggi(int dato) { } int main() { int numero = 1; leggi(&numero); leggi(&let numero); }";
    let codes = codes_of(&check_source(source, ParseLimits::default()));
    assert_eq!(codes, ["E0223", "E0223"]);
}

// ====== test_check_rejects_reference_parameters_of_unowned_types ====== //
#[test]
fn test_check_rejects_reference_parameters_of_unowned_types() {
    for parameter in ["&int numero", "&let string testo", "&bool attivo"] {
        let source = format!("function void usa({parameter}) {{ }} int main() {{ }}");
        let diagnostics = check_source(&source, ParseLimits::default());
        assert_eq!(codes_of(&diagnostics), ["E1008"], "{source}");
        let span = diagnostics[0].span;
        assert_eq!(
            &source[span.start.byte_offset..span.end.byte_offset],
            parameter
        );
    }
}

// ====== test_check_rejects_reference_parameters_used_as_values ====== //
#[test]
fn test_check_rejects_reference_parameters_used_as_values() {
    for body in ["buffer copia = dati;", "let dati = buffer_new(1);"] {
        let source = format!("function void usa(&let buffer dati) {{ {body} }} int main() {{ }}");
        assert_eq!(
            codes_of(&check_source(&source, ParseLimits::default())),
            ["E1004"],
            "{source}"
        );
    }
    let returned = "function crea(&buffer dati): buffer { return dati; } int main() { }";
    assert_eq!(
        codes_of(&check_source(returned, ParseLimits::default())),
        ["E1004"]
    );
}

// ====== test_check_forwards_reference_parameters_without_markers ====== //
#[test]
fn test_check_forwards_reference_parameters_without_markers() {
    let source = "function void riempi(&let buffer dati) { buffer_set(dati, 0, u8(1)); } function primo(&buffer dati): u8 { return buffer_get(dati, 0); } int main() { }";
    let diagnostics = check_source(source, ParseLimits::default());
    assert!(diagnostics.is_empty(), "{diagnostics:?}");
}

// ====== test_check_rejects_exclusive_forwarding_of_shared_parameters ====== //
#[test]
fn test_check_rejects_exclusive_forwarding_of_shared_parameters() {
    for body in [
        "buffer_set(dati, 0, u8(1));",
        "buffer_set(&let dati, 0, u8(1));",
    ] {
        let source = format!("function void usa(&buffer dati) {{ {body} }} int main() {{ }}");
        assert_eq!(
            codes_of(&check_source(&source, ParseLimits::default())),
            ["E1009"],
            "{source}"
        );
    }
}

// ====== test_check_keeps_getline_destination_rules ====== //
#[test]
fn test_check_keeps_getline_destination_rules() {
    let diagnostics = check_main("int numero = 0; getline(&numero);");
    assert_eq!(codes_of(&diagnostics), ["E0221"]);
    assert!(check_main("int numero = 0; getline(&let numero);").is_empty());
}

// ====== test_check_reports_unknown_name_inside_shared_access ====== //
#[test]
fn test_check_reports_unknown_name_inside_shared_access() {
    let codes = codes_of(&check_main("int dato = somma(&assente);"));
    assert!(codes.contains(&"E0204"), "{codes:?}");
}

// ====== test_check_reference_error_messages_are_exact ====== //
#[test]
fn test_check_reference_error_messages_are_exact() {
    let expected = [
        (
            SemanticError::ReferenceConflict,
            "E1002",
            "L'argomento usa una variabile già passata con &let nella stessa chiamata.",
            "Passa la variabile una sola volta oppure usa solo riferimenti & di lettura.",
        ),
        (
            SemanticError::ReferenceAsValue,
            "E1004",
            "Un riferimento non può essere usato come valore.",
            "Passa il riferimento direttamente a un parametro riferimento, senza salvarlo né restituirlo.",
        ),
        (
            SemanticError::GlobalBuffer,
            "E1005",
            "Un buffer non può essere una variabile globale.",
            "Dichiara il buffer dentro una funzione e passalo con & o &let.",
        ),
        (
            SemanticError::ReferenceToUnownedType,
            "E1008",
            "Un parametro riferimento richiede un tipo posseduto.",
            "Usa un parametro per valore: solo buffer e struct ammettono & e &let.",
        ),
        (
            SemanticError::ReferenceArgumentMismatch,
            "E1009",
            "L'argomento non corrisponde all'accesso del parametro.",
            "Usa &nome per un parametro &tipo e &let nome per un parametro &let tipo.",
        ),
        (
            SemanticError::ReservedBufferName,
            "E0225",
            "Il nome della funzione è riservato alle operazioni sui buffer.",
            "Scegli un nome diverso da buffer_new, buffer_len, buffer_get, buffer_set e buffer_copy.",
        ),
    ];
    for (error, code, message, suggestion) in expected {
        assert_eq!(error.describe_error(), (code, message, suggestion));
    }
}
