use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_rejects_value_in_void_return ====== //
#[test]
fn test_check_rejects_value_in_void_return() {
    let errors = check_source(
        "function void saluta() { return 1; }",
        ParseLimits::default(),
    );
    assert_eq!(errors.len(), 1);
    assert_eq!(
        errors[0].kind.describe_error(),
        (
            "E0209",
            "Una funzione void non può restituire un valore.",
            "Usa return; oppure dichiara un tipo di risultato per la funzione."
        )
    );
}

// ====== test_check_rejects_missing_return_value ====== //
#[test]
fn test_check_rejects_missing_return_value() {
    let errors = check_source("function numero(): int { return; }", ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(
        errors[0].kind.describe_error(),
        (
            "E0210",
            "Il return di una funzione con risultato richiede un valore.",
            "Aggiungi un'espressione dopo return oppure dichiara la funzione void."
        )
    );
}

// ====== test_check_accepts_valid_ordinary_returns ====== //
#[test]
fn test_check_accepts_valid_ordinary_returns() {
    let source = "function void saluta() { return; } function void termina() {} function numero(): int { return 1; } int main() {}";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_rejects_nested_invalid_returns ====== //
#[test]
fn test_check_rejects_nested_invalid_returns() {
    let bodies = [
        "{ return 1; }",
        "if (true) { return 1; }",
        "while (true) { return 1; }",
        "for (int indice = 0; indice < 1; indice++) { return 1; }",
    ];
    for body in bodies {
        let source = format!("function void saluta() {{ {body} }}");
        let errors = check_source(&source, ParseLimits::default());
        assert_eq!(errors.len(), 1);
        assert_eq!(errors[0].kind.describe_error().0, "E0209");
    }
}

// ====== test_check_does_not_share_return_contract_between_functions ====== //
#[test]
fn test_check_does_not_share_return_contract_between_functions() {
    let source = "function void saluta() { return; } function numero(): int { return; } function void termina() { return 1; } int main() { return 0; }";
    let errors = check_source(source, ParseLimits::default());
    let codes: Vec<_> = errors
        .iter()
        .map(|error| error.kind.describe_error().0)
        .collect();
    assert_eq!(codes, ["E0210", "E0209"]);
}

// ====== test_check_points_to_return_statement ====== //
#[test]
fn test_check_points_to_return_statement() {
    let errors = check_source(
        "function void saluta() {\n    return 1;\n}",
        ParseLimits::default(),
    );
    assert_eq!(errors[0].span.start.line_number, 2);
    assert_eq!(errors[0].span.start.column_number, 5);
    assert_eq!(errors[0].span.end.line_number, 2);
    assert_eq!(errors[0].span.end.column_number, 14);
}

// ====== test_check_limits_return_diagnostics ====== //
#[test]
fn test_check_limits_return_diagnostics() {
    let limits = ParseLimits {
        maximum_errors: 1,
        ..ParseLimits::default()
    };
    let errors = check_source("function void saluta() { return 1; return 2; }", limits);
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0209");
}

// ====== test_check_preserves_main_return_forms ====== //
#[test]
fn test_check_preserves_main_return_forms() {
    for source in ["int main() {}", "int main() { return 0; }"] {
        assert!(check_source(source, ParseLimits::default()).is_empty());
    }
}

// ====== test_check_accepts_return_in_literal_true_branch ====== //
#[test]
fn test_check_accepts_return_in_literal_true_branch() {
    let source = "function numero(): int { if (true) { return 1; } }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_limits_long_invalid_return_sequence ====== //
#[test]
fn test_check_limits_long_invalid_return_sequence() {
    let body = "return 1;\n".repeat(10000);
    let source = format!("function void saluta() {{\n{body}}}");
    let errors = check_source(&source, ParseLimits::default());
    assert_eq!(errors.len(), ParseLimits::default().maximum_errors);
    assert!(
        errors
            .iter()
            .all(|error| error.kind.describe_error().0 == "E0209")
    );
}
