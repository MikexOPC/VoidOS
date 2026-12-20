use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_reports_unknown_variable ====== //
#[test]
fn test_check_reports_unknown_variable() {
    let errors = check_source("int main() { return sconosciuta; }", ParseLimits::default());
    assert_eq!(errors[0].kind.describe_error().0, "E0204");
    assert_eq!(
        errors[0].kind.describe_error().1,
        "Variabile non definita nello scope corrente."
    );
}

// ====== test_check_reports_duplicate_variable ====== //
#[test]
fn test_check_reports_duplicate_variable() {
    let errors = check_source(
        "int main() { int numero = 1; int numero = 2; }",
        ParseLimits::default(),
    );
    assert_eq!(errors[0].kind.describe_error().0, "E0205");
    assert_eq!(
        errors[0].kind.describe_error().1,
        "Nome di variabile già dichiarato nello stesso scope."
    );
}

// ====== test_check_rejects_const_assignment_and_increment ====== //
#[test]
fn test_check_rejects_const_assignment_and_increment() {
    for modification in ["let numero = 2;", "numero++;"] {
        let source = format!("int main() {{ const int numero = 1; {modification} }}");
        let errors = check_source(&source, ParseLimits::default());
        assert_eq!(errors[0].kind.describe_error().0, "E0206");
        assert_eq!(
            errors[0].kind.describe_error().1,
            "Una variabile const non può essere modificata."
        );
    }
}

// ====== test_check_accepts_nested_shadowing ====== //
#[test]
fn test_check_accepts_nested_shadowing() {
    let source = "int main() { const int numero = 1; { int numero = numero + 1; let numero = 3; } return numero; }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_hides_block_and_for_variables ====== //
#[test]
fn test_check_hides_block_and_for_variables() {
    for source in [
        "int main() { { int numero = 1; } return numero; }",
        "int main() { for (int indice = 0; indice < 5; indice++) {} return indice; }",
    ] {
        assert_eq!(
            check_source(source, ParseLimits::default())[0]
                .kind
                .describe_error()
                .0,
            "E0204"
        );
    }
}

// ====== test_check_resolves_parameters_and_globals ====== //
#[test]
fn test_check_resolves_parameters_and_globals() {
    let source = "function calcolo(int parametro): int { return parametro + globale; } int globale = 10; int main() { return globale; }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_rejects_parameter_redeclaration ====== //
#[test]
fn test_check_rejects_parameter_redeclaration() {
    let source = "function calcolo(int parametro): int { int parametro = 1; return parametro; }";
    assert_eq!(
        check_source(source, ParseLimits::default())[0]
            .kind
            .describe_error()
            .0,
        "E0205"
    );
}

// ====== test_check_rejects_self_reference_and_later_locals ====== //
#[test]
fn test_check_rejects_self_reference_and_later_locals() {
    for source in [
        "int main() { int numero = numero; }",
        "int main() { print(\"%d\", numero); int numero = 1; }",
    ] {
        assert_eq!(
            check_source(source, ParseLimits::default())[0]
                .kind
                .describe_error()
                .0,
            "E0204"
        );
    }
}
