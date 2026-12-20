use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_reports_undefined_function ====== //
#[test]
fn test_check_reports_undefined_function() {
    let errors = check_source("int main() { inesistente(); }", ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(
        errors[0].kind.describe_error(),
        (
            "E0213",
            "La funzione chiamata non è definita nel file.",
            "Controlla il nome o definisci la funzione nel file."
        )
    );
}

// ====== test_check_reports_duplicate_function ====== //
#[test]
fn test_check_reports_duplicate_function() {
    let errors = check_source(
        "function void saluta() {} function void saluta() {}",
        ParseLimits::default(),
    );
    assert_eq!(errors.len(), 1);
    assert_eq!(
        errors[0].kind.describe_error(),
        (
            "E0212",
            "Nome di funzione già definito nello stesso file.",
            "Usa un nome diverso per ogni funzione ordinaria."
        )
    );
}

// ====== test_check_reports_wrong_argument_count ====== //
#[test]
fn test_check_reports_wrong_argument_count() {
    for arguments in ["", "1, 2"] {
        let source =
            format!("function void saluta(int numero) {{}} int main() {{ saluta({arguments}); }}");
        let errors = check_source(&source, ParseLimits::default());
        assert_eq!(errors.len(), 1);
        assert_eq!(
            errors[0].kind.describe_error(),
            (
                "E0214",
                "Il numero di argomenti non coincide con i parametri della funzione.",
                "Passa un argomento per ogni parametro dichiarato."
            )
        );
    }
}

// ====== test_check_accepts_call_before_definition ====== //
#[test]
fn test_check_accepts_call_before_definition() {
    let source = "int main() { saluta(1); } function void saluta(int numero) {}";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_accepts_recursive_calls ====== //
#[test]
fn test_check_accepts_recursive_calls() {
    let source = "function numero(int valore): int { return numero(valore); } function void primo() { secondo(); } function void secondo() { primo(); }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_suppresses_arity_for_ambiguous_function ====== //
#[test]
fn test_check_suppresses_arity_for_ambiguous_function() {
    let source = "function void saluta() {} function void saluta(int numero) {} int main() { saluta(1, 2); }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0212");
}

// ====== test_check_checks_calls_in_global_initializers ====== //
#[test]
fn test_check_checks_calls_in_global_initializers() {
    let source = "int globale = numero(); function numero(): int { return 1; }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
    let source = "int globale = numero(1); function numero(): int { return 1; }";
    assert_eq!(
        check_source(source, ParseLimits::default())[0]
            .kind
            .describe_error()
            .0,
        "E0214"
    );
}

// ====== test_check_checks_nested_calls_independently ====== //
#[test]
fn test_check_checks_nested_calls_independently() {
    let source = "function void saluta(int numero) {} int main() { saluta(inesistente()); }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0213");
}

// ====== test_check_checks_calls_after_return ====== //
#[test]
fn test_check_checks_calls_after_return() {
    let errors = check_source(
        "int main() { return 0; inesistente(); }",
        ParseLimits::default(),
    );
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0213");
}
