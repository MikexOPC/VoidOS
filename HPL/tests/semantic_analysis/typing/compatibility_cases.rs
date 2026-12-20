use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_rejects_incompatible_initializer ====== //
#[test]
fn test_check_rejects_incompatible_initializer() {
    let errors = check_source("int main() { int numero = true; }", ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(
        errors[0].kind.describe_error(),
        (
            "E0215",
            "Il valore non ha il tipo richiesto dalla dichiarazione.",
            "Usa un valore del tipo dichiarato o una conversione esplicita."
        )
    );
}

// ====== test_check_rejects_incompatible_assignment ====== //
#[test]
fn test_check_rejects_incompatible_assignment() {
    let errors = check_source(
        "int main() { bool pronto = true; let pronto = 1; }",
        ParseLimits::default(),
    );
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0215");
}

// ====== test_check_rejects_implicit_integer_conversion ====== //
#[test]
fn test_check_rejects_implicit_integer_conversion() {
    let source = "int main() { int piccolo = 1; int grande: i64 = piccolo; }";
    assert_eq!(
        check_source(source, ParseLimits::default())[0]
            .kind
            .describe_error()
            .0,
        "E0215"
    );
}

// ====== test_check_rejects_incompatible_argument ====== //
#[test]
fn test_check_rejects_incompatible_argument() {
    let source = "function void prova(bool pronto) {} int main() { prova(1); }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0215");
}

// ====== test_check_rejects_incompatible_return ====== //
#[test]
fn test_check_rejects_incompatible_return() {
    let source = "function pronto(): bool { return 1; }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0215");
}

// ====== test_check_propagates_function_result_type ====== //
#[test]
fn test_check_propagates_function_result_type() {
    let source = "function numero(): i64 { return 40000; } int main() { int numero = numero(); }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0215");
}

// ====== test_check_rejects_void_value ====== //
#[test]
fn test_check_rejects_void_value() {
    let source = "function void saluta() {} int main() { int numero = saluta(); }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(
        errors[0].kind.describe_error(),
        (
            "E0218",
            "Una chiamata void non produce un valore.",
            "Usa la chiamata come istruzione oppure dichiara un risultato."
        )
    );
}

// ====== test_check_accepts_typed_recursive_calls ====== //
#[test]
fn test_check_accepts_typed_recursive_calls() {
    let source = "function numero(int valore: i64): i64 { if (valore == 0) { return 0; } return numero(valore - 1); } int main() { int grande: i64 = numero(40000); }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_resolves_boolean_call_in_condition ====== //
#[test]
fn test_check_resolves_boolean_call_in_condition() {
    let source = "function pronto(): bool { return true; } int main() { if (pronto()) {} }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
    let source = "function numero(): int { return 1; } int main() { if (numero()) {} }";
    assert_eq!(
        check_source(source, ParseLimits::default())[0]
            .kind
            .describe_error()
            .0,
        "E0207"
    );
}
