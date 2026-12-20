use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_reports_missing_return_path ====== //
#[test]
fn test_check_reports_missing_return_path() {
    let errors = check_source("function numero(): int {}", ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(
        errors[0].kind.describe_error(),
        (
            "E0211",
            "Un percorso della funzione con risultato può raggiungere la fine senza return.",
            "Aggiungi un return con valore nei percorsi che raggiungono la fine del corpo."
        )
    );
}

// ====== test_check_requires_both_unknown_condition_branches ====== //
#[test]
fn test_check_requires_both_unknown_condition_branches() {
    let source = "function numero(bool pronto): int { if (pronto) { return 1; } }";
    assert_eq!(
        check_source(source, ParseLimits::default())[0]
            .kind
            .describe_error()
            .0,
        "E0211"
    );
    let source =
        "function numero(bool pronto): int { if (pronto) { return 1; } else { return 2; } }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_selects_literal_condition_branch ====== //
#[test]
fn test_check_selects_literal_condition_branch() {
    for body in [
        "if (true) { return 1; }",
        "if (false) {} else { return 1; }",
    ] {
        let source = format!("function numero(): int {{ {body} }}");
        assert!(check_source(&source, ParseLimits::default()).is_empty());
    }
    let source = "function numero(): int { if (false) { return 1; } }";
    assert_eq!(
        check_source(source, ParseLimits::default())[0]
            .kind
            .describe_error()
            .0,
        "E0211"
    );
}

// ====== test_check_accepts_true_loops_without_reachable_exit ====== //
#[test]
fn test_check_accepts_true_loops_without_reachable_exit() {
    for body in [
        "while (true) {}",
        "while (true) { continue; break; }",
        "while (true) { if (false) { break; } }",
        "for (int indice = 0; true; indice++) {}",
    ] {
        let source = format!("function attesa(): int {{ {body} }}");
        assert!(check_source(&source, ParseLimits::default()).is_empty());
    }
}

// ====== test_check_rejects_true_loops_with_reachable_exit ====== //
#[test]
fn test_check_rejects_true_loops_with_reachable_exit() {
    for body in [
        "while (true) { break; }",
        "for (int indice = 0; true; indice++) { break; }",
    ] {
        let source = format!("function attesa(): int {{ {body} }}");
        assert_eq!(
            check_source(&source, ParseLimits::default())[0]
                .kind
                .describe_error()
                .0,
            "E0211"
        );
    }
}

// ====== test_check_consumes_only_innermost_break ====== //
#[test]
fn test_check_consumes_only_innermost_break() {
    let source = "function attesa(): int { while (true) { while (true) { break; } } }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
    let source = "function attesa(): int { while (true) { while (true) { break; } break; } }";
    assert_eq!(
        check_source(source, ParseLimits::default())[0]
            .kind
            .describe_error()
            .0,
        "E0211"
    );
}

// ====== test_check_requires_return_after_false_or_unknown_loop ====== //
#[test]
fn test_check_requires_return_after_false_or_unknown_loop() {
    for condition in ["false", "pronto"] {
        let source =
            format!("function numero(bool pronto): int {{ while ({condition}) {{ return 1; }} }}");
        assert_eq!(
            check_source(&source, ParseLimits::default())[0]
                .kind
                .describe_error()
                .0,
            "E0211"
        );
    }
}

// ====== test_check_keeps_unreachable_name_errors ====== //
#[test]
fn test_check_keeps_unreachable_name_errors() {
    let errors = check_source(
        "function numero(): int { return 1; print(\"%d\", ignoto); }",
        ParseLimits::default(),
    );
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0204");
}

// ====== test_check_avoids_missing_value_error_cascade ====== //
#[test]
fn test_check_avoids_missing_value_error_cascade() {
    let errors = check_source("function numero(): int { return; }", ParseLimits::default());
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0210");
}

// ====== test_check_accepts_return_after_possibly_completing_loop ====== //
#[test]
fn test_check_accepts_return_after_possibly_completing_loop() {
    let source = "function numero(bool pronto): int { while (pronto) { break; } return 1; }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}
