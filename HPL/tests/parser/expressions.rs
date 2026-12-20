use language_compiler::abstract_syntax_tree::{ExpressionKind, StatementKind};
use language_compiler::parser::{ParseLimits, parse_source};

// ====== test_parser_preserves_arithmetic_precedence ====== //
#[test]
fn test_parser_preserves_arithmetic_precedence() {
    let report = parse_source("int main() { return 2 + 3 * 4; }", ParseLimits::default());
    assert!(report.diagnostics.is_empty());
    let StatementKind::Return(Some(root)) = report.program.statements[0].kind else {
        panic!("return atteso");
    };
    let ExpressionKind::Binary {
        ref operator,
        right,
        ..
    } = report.program.expressions[root].kind
    else {
        panic!("somma attesa");
    };
    assert_eq!(operator, "+");
    assert!(
        matches!(&report.program.expressions[right].kind, ExpressionKind::Binary { operator, .. } if operator == "*")
    );
}

// ====== test_parser_preserves_parentheses_and_left_associativity ====== //
#[test]
fn test_parser_preserves_parentheses_and_left_associativity() {
    let report = parse_source(
        "int main() { return (10 - 3 - 2) * 4; }",
        ParseLimits::default(),
    );
    let StatementKind::Return(Some(root)) = report.program.statements[0].kind else {
        panic!("return atteso");
    };
    let ExpressionKind::Binary { left, .. } = report.program.expressions[root].kind else {
        panic!("prodotto atteso");
    };
    let ExpressionKind::Binary { left, .. } = report.program.expressions[left].kind else {
        panic!("sottrazione attesa");
    };
    assert!(
        matches!(&report.program.expressions[left].kind, ExpressionKind::Binary { operator, .. } if operator == "-")
    );
}

// ====== test_parser_preserves_logical_precedence ====== //
#[test]
fn test_parser_preserves_logical_precedence() {
    let report = parse_source(
        "int main() { bool valore = true || false && false; }",
        ParseLimits::default(),
    );
    let StatementKind::Variable(ref declaration) = report.program.statements[0].kind else {
        panic!("variabile attesa");
    };
    let ExpressionKind::Binary {
        ref operator,
        right,
        ..
    } = report.program.expressions[declaration.initializer].kind
    else {
        panic!("OR atteso");
    };
    assert_eq!(operator, "||");
    assert!(
        matches!(&report.program.expressions[right].kind, ExpressionKind::Binary { operator, .. } if operator == "&&")
    );
}

// ====== test_parser_recognizes_unary_minus_and_nested_calls ====== //
#[test]
fn test_parser_recognizes_unary_minus_and_nested_calls() {
    let report = parse_source(
        "int main() { return somma(-10, int(20)); }",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty());
    assert!(
        report
            .program
            .expressions
            .iter()
            .any(|expression| matches!(expression.kind, ExpressionKind::Negate(_)))
    );
    assert_eq!(
        report
            .program
            .expressions
            .iter()
            .filter(|expression| matches!(expression.kind, ExpressionKind::Call { .. }))
            .count(),
        2
    );
}

// ====== test_parser_distinguishes_conversion_call_from_declaration ====== //
#[test]
fn test_parser_distinguishes_conversion_call_from_declaration() {
    let source = "int main() { int(1); double(1); (somma(1, 2)); }";
    assert!(
        parse_source(source, ParseLimits::default())
            .diagnostics
            .is_empty()
    );
}

// ====== test_parser_distinguishes_shared_and_exclusive_access_arguments ====== //
#[test]
fn test_parser_distinguishes_shared_and_exclusive_access_arguments() {
    let report = parse_source(
        "int main() { copia(&let destinazione, &origine, valore); }",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let kinds: Vec<_> = report
        .program
        .expressions
        .iter()
        .map(|expression| &expression.kind)
        .collect();
    assert!(kinds.contains(&&ExpressionKind::MutableAccess("destinazione".to_owned())));
    assert!(kinds.contains(&&ExpressionKind::SharedAccess("origine".to_owned())));
    assert!(kinds.contains(&&ExpressionKind::Name("valore".to_owned())));
}

// ====== test_parser_gives_shared_access_the_span_of_ampersand_and_name ====== //
#[test]
fn test_parser_gives_shared_access_the_span_of_ampersand_and_name() {
    let source = "int main() { leggi(&dati); }";
    let report = parse_source(source, ParseLimits::default());
    let access = report
        .program
        .expressions
        .iter()
        .find(|expression| matches!(expression.kind, ExpressionKind::SharedAccess(_)))
        .expect("accesso condiviso");
    let span = access.span;
    assert_eq!(
        &source[span.start.byte_offset..span.end.byte_offset],
        "&dati"
    );
}

// ====== test_parser_rejects_ampersand_without_name ====== //
#[test]
fn test_parser_rejects_ampersand_without_name() {
    for (source, code) in [
        ("int main() { leggi(&10); }", "E0116"),
        ("int main() { leggi(&); }", "E0116"),
        ("int main() { leggi(&let 10); }", "E0115"),
        ("int main() { leggi(&let); }", "E0115"),
    ] {
        let report = parse_source(source, ParseLimits::default());
        assert!(
            report
                .diagnostics
                .iter()
                .any(|error| error.kind.describe_error().0 == code),
            "{source}: {:?}",
            report.diagnostics
        );
    }
}
