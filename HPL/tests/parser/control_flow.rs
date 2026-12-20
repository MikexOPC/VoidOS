use language_compiler::abstract_syntax_tree::StatementKind;
use language_compiler::parser::{ParseLimits, parse_source};

// ====== test_parser_recognizes_if_else_if_and_else ====== //
#[test]
fn test_parser_recognizes_if_else_if_and_else() {
    let source = "int main() { if (true) {} else if (false) {} else {} }";
    let report = parse_source(source, ParseLimits::default());
    assert!(report.diagnostics.is_empty());
    assert_eq!(
        report
            .program
            .statements
            .iter()
            .filter(|statement| matches!(statement.kind, StatementKind::If { .. }))
            .count(),
        2
    );
}

// ====== test_parser_recognizes_while_and_loop_exits ====== //
#[test]
fn test_parser_recognizes_while_and_loop_exits() {
    let report = parse_source(
        "int main() { while (true) { if (false) { break; } continue; } }",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty());
    assert!(
        report
            .program
            .statements
            .iter()
            .any(|statement| matches!(statement.kind, StatementKind::While { .. }))
    );
    assert!(
        report
            .program
            .statements
            .iter()
            .any(|statement| statement.kind == StatementKind::Break)
    );
    assert!(
        report
            .program
            .statements
            .iter()
            .any(|statement| statement.kind == StatementKind::Continue)
    );
}

// ====== test_parser_keeps_for_header_parts_distinct ====== //
#[test]
fn test_parser_keeps_for_header_parts_distinct() {
    let report = parse_source(
        "int main() { for (int indice = 0; indice < 10; indice++) {} }",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty());
    let statement = report
        .program
        .statements
        .iter()
        .find(|statement| matches!(statement.kind, StatementKind::For { .. }))
        .expect("for atteso");
    let StatementKind::For {
        initializer,
        update,
        ..
    } = statement.kind
    else {
        panic!("for atteso");
    };
    assert!(matches!(
        report.program.statements[initializer].kind,
        StatementKind::Variable(_)
    ));
    assert!(matches!(
        report.program.statements[update].kind,
        StatementKind::Increment(_)
    ));
}

// ====== test_parser_requires_braces ====== //
#[test]
fn test_parser_requires_braces() {
    let report = parse_source("int main() { if (true) return 0; }", ParseLimits::default());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0107");
}

// ====== test_parser_recognizes_assignment_in_for_header ====== //
#[test]
fn test_parser_recognizes_assignment_in_for_header() {
    let source = "int main() { int indice = 0; for (let indice = 1; indice < 5; let indice = indice + 1) {} }";
    assert!(
        parse_source(source, ParseLimits::default())
            .diagnostics
            .is_empty()
    );
}

// ====== test_parser_rejects_unapproved_call_update_in_for ====== //
#[test]
fn test_parser_rejects_unapproved_call_update_in_for() {
    let source = "int main() { for (int indice = 0; indice < 5; aggiorna()) {} }";
    assert_eq!(
        parse_source(source, ParseLimits::default()).diagnostics[0]
            .kind
            .describe_error()
            .0,
        "E0112"
    );
}
