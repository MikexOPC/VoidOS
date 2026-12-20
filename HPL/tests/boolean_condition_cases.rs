use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;
use language_compiler::source_reader::SourceLimits;

// ====== test_check_rejects_numeric_conditions ====== //
#[test]
fn test_check_rejects_numeric_conditions() {
    for body in [
        "if (1) {}",
        "while (-1) {}",
        "for (int indice = 0; indice; indice++) {}",
    ] {
        let source = format!("int main() {{ {body} }}");
        let errors = check_source(&source, ParseLimits::default());
        assert_eq!(errors.len(), 1);
        assert_eq!(
            errors[0].kind.describe_error(),
            (
                "E0207",
                "La condizione deve avere tipo bool.",
                "Usa un valore bool o un confronto nella condizione."
            )
        );
    }
}

// ====== test_check_points_to_invalid_condition ====== //
#[test]
fn test_check_points_to_invalid_condition() {
    let errors = check_source("int main() {\n if (42) {}\n}", ParseLimits::default());
    assert_eq!(errors[0].span.start.line_number, 2);
    assert_eq!(errors[0].span.start.column_number, 6);
    assert_eq!(errors[0].span.end.column_number, 8);
}

// ====== test_check_rejects_non_boolean_logical_operands ====== //
#[test]
fn test_check_rejects_non_boolean_logical_operands() {
    for expression in ["1 && true", "true || 1", "true && \"testo\""] {
        let source = format!("int main() {{ if ({expression}) {{}} }}");
        let errors = check_source(&source, ParseLimits::default());
        assert_eq!(errors.len(), 1);
        assert_eq!(
            errors[0].kind.describe_error(),
            (
                "E0208",
                "L'operando di && o || deve avere tipo bool.",
                "Usa un valore bool o un confronto come operando."
            )
        );
    }
}

// ====== test_check_accepts_boolean_parameters_and_shadowing ====== //
#[test]
fn test_check_accepts_boolean_parameters_and_shadowing() {
    let source = "bool globale = true; function void prova(bool pronto) { if (pronto && globale) {} } int main() { int pronto = 1; { bool pronto = false; while (pronto || globale) { break; } } }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_restores_shadowed_numeric_type ====== //
#[test]
fn test_check_restores_shadowed_numeric_type() {
    let source =
        "int main() { int pronto = 1; { bool pronto = true; if (pronto) {} } if (pronto) {} }";
    let errors = check_source(source, ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0207");
}

// ====== test_check_suppresses_boolean_error_cascades ====== //
#[test]
fn test_check_suppresses_boolean_error_cascades() {
    let errors = check_source(
        "int main() { if ((true || 1) && true) {} if (ignoto || false) {} }",
        ParseLimits::default(),
    );
    assert_eq!(errors.len(), 2);
    assert_eq!(errors[0].kind.describe_error().0, "E0208");
    assert_eq!(errors[1].kind.describe_error().0, "E0204");
}

// ====== test_check_accepts_declared_boolean_call_result ====== //
#[test]
fn test_check_accepts_declared_boolean_call_result() {
    let source = "function verifica(): bool { return true; } int main() { if (verifica()) {} }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_handles_long_boolean_expression ====== //
#[test]
fn test_check_handles_long_boolean_expression() {
    let condition = std::iter::repeat_n("true", 10000)
        .collect::<Vec<_>>()
        .join(" || ");
    let source = format!("int main() {{ if ({condition}) {{}} }}");
    let limits = ParseLimits {
        source: SourceLimits {
            maximum_line_bytes: 100000,
            ..SourceLimits::default()
        },
        ..ParseLimits::default()
    };
    assert!(check_source(&source, limits).is_empty());
}

// ====== test_check_limits_boolean_errors ====== //
#[test]
fn test_check_limits_boolean_errors() {
    let limits = ParseLimits {
        maximum_errors: 1,
        ..ParseLimits::default()
    };
    assert_eq!(
        check_source("int main() { if (1 || 2) {} while (3) {} }", limits).len(),
        1
    );
}

// ====== test_check_points_to_non_boolean_operand ====== //
#[test]
fn test_check_points_to_non_boolean_operand() {
    let errors = check_source("int main() { if (true || 12) {} }", ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].span.start.column_number, 26);
    assert_eq!(errors[0].span.end.column_number, 28);
}

// ====== test_check_terminates_on_mutated_conditions ====== //
#[test]
fn test_check_terminates_on_mutated_conditions() {
    let fragments = ["true", "1", "ignoto", "||", "&&", "(", ")", "\0"];
    for index in 0..200 {
        let expression = (0..20)
            .map(|offset| fragments[(index + offset * 7) % fragments.len()])
            .collect::<Vec<_>>()
            .join(" ");
        let source = format!("int main() {{ if ({expression}) {{}} }}");
        let errors = check_source(&source, ParseLimits::default());
        assert!(errors.len() <= ParseLimits::default().maximum_errors);
    }
}
