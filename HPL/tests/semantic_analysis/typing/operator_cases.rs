use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_rejects_boolean_arithmetic ====== //
#[test]
fn test_check_rejects_boolean_arithmetic() {
    for expression in ["true + false", "true < false", "-true"] {
        let source = format!("int main() {{ print(\"%d\", {expression}); }}");
        let errors = check_source(&source, ParseLimits::default());
        assert_eq!(errors.len(), 1);
        assert_eq!(
            errors[0].kind.describe_error(),
            (
                "E0216",
                "I tipi degli operandi non sono compatibili con l'operatore.",
                "Usa operandi dei tipi richiesti e interi dello stesso tipo."
            )
        );
    }
}

// ====== test_check_rejects_mixed_integer_arithmetic ====== //
#[test]
fn test_check_rejects_mixed_integer_arithmetic() {
    let source =
        "int main() { int piccolo = 1; int grande: i64 = 1; print(\"%d\", piccolo + grande); }";
    assert_eq!(
        check_source(source, ParseLimits::default())[0]
            .kind
            .describe_error()
            .0,
        "E0216"
    );
}

// ====== test_check_accepts_boolean_equality ====== //
#[test]
fn test_check_accepts_boolean_equality() {
    let source = "int main() { bool pronto = true == false; let pronto = true != false; }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_rejects_boolean_increment ====== //
#[test]
fn test_check_rejects_boolean_increment() {
    let source = "int main() { bool pronto = true; pronto++; }";
    assert_eq!(
        check_source(source, ParseLimits::default())[0]
            .kind
            .describe_error()
            .0,
        "E0216"
    );
}

// ====== test_check_rejects_void_argument ====== //
#[test]
fn test_check_rejects_void_argument() {
    let source = "function void saluta() {} int main() { print(\"%d\", saluta()); }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0218");
}

// ====== test_check_suppresses_nested_type_error_cascade ====== //
#[test]
fn test_check_suppresses_nested_type_error_cascade() {
    let source = "function numero(int valore): i64 { return 1; } int main() { int numero = numero(true + 1); }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0216");
}
