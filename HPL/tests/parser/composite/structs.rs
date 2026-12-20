use language_compiler::abstract_syntax_tree::{ExpressionKind, StatementKind};
use language_compiler::parser::{ParseLimits, parse_source};

const FIELDS_SOURCE: &str = "struct Mix { int numero; int piccolo: u8; string nome; buffer dati; bool attivo; Punto origine; }";

// ====== test_parser_reads_struct_fields_with_their_declared_types ====== //
#[test]
fn test_parser_reads_struct_fields_with_their_declared_types() {
    let report = parse_source(FIELDS_SOURCE, ParseLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let declaration = &report.program.structs[0];
    assert_eq!(declaration.name, "Mix");
    assert!(!declaration.is_public);
    let fields: Vec<_> = declaration
        .fields
        .iter()
        .map(|field| (field.name.as_str(), field.declared_type.as_str()))
        .collect();
    assert_eq!(
        fields,
        [
            ("numero", "i32"),
            ("piccolo", "u8"),
            ("nome", "string"),
            ("dati", "buffer"),
            ("attivo", "bool"),
            ("origine", "Punto"),
        ]
    );
}

// ====== test_parser_reads_public_struct_with_span_from_public ====== //
#[test]
fn test_parser_reads_public_struct_with_span_from_public() {
    let source = "#use \"altro.hpl\";\npublic struct Punto { int x; }";
    let report = parse_source(source, ParseLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let declaration = &report.program.structs[0];
    assert!(declaration.is_public);
    assert_eq!(declaration.span.start.line_number, 2);
    assert_eq!(declaration.span.start.column_number, 1);
}

// ====== test_parser_reads_variables_parameters_and_results_of_struct_type ====== //
#[test]
fn test_parser_reads_variables_parameters_and_results_of_struct_type() {
    let source = "struct Punto { int x; } function sposta(&let Punto p, Punto d): Punto { return d; } int main() { Punto a = Punto(1); const Punto b = Punto(2); }";
    let report = parse_source(source, ParseLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let function = &report.program.functions[0];
    assert_eq!(function.return_type, "Punto");
    let types: Vec<_> = function
        .parameters
        .iter()
        .map(|parameter| parameter.declared_type.as_str())
        .collect();
    assert_eq!(types, ["Punto", "Punto"]);
    let declared: Vec<_> = report
        .program
        .statements
        .iter()
        .filter_map(|statement| match &statement.kind {
            StatementKind::Variable(declaration) => {
                Some((declaration.declared_type.as_str(), declaration.is_constant))
            }
            _ => None,
        })
        .collect();
    assert_eq!(declared, [("Punto", false), ("Punto", true)]);
}

// ====== test_parser_reads_global_variable_of_struct_type ====== //
#[test]
fn test_parser_reads_global_variable_of_struct_type() {
    let source = "struct Punto { int x; } Punto origine = Punto(0); int main() {}";
    let report = parse_source(source, ParseLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.program.global_variables.len(), 1);
}

// ====== test_parser_reads_chained_field_access_with_full_span ====== //
#[test]
fn test_parser_reads_chained_field_access_with_full_span() {
    let source = "int main() { int z = a.b.c; }";
    let report = parse_source(source, ParseLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let outer = report
        .program
        .expressions
        .iter()
        .rev()
        .find(|expression| {
            matches!(&expression.kind, ExpressionKind::FieldAccess { field, .. } if field == "c")
        })
        .expect("accesso esterno");
    let span = outer.span;
    assert_eq!(
        &source[span.start.byte_offset..span.end.byte_offset],
        "a.b.c"
    );
}

// ====== test_parser_reads_field_assignment_paths ====== //
#[test]
fn test_parser_reads_field_assignment_paths() {
    let report = parse_source(
        "int main() { let p.x = 3; let a.b.c = 1; let n = 2; }",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let kinds: Vec<_> = report
        .program
        .statements
        .iter()
        .filter_map(|statement| match &statement.kind {
            StatementKind::AssignField { name, fields, .. } => {
                Some((name.as_str(), fields.clone()))
            }
            StatementKind::Assign { name, .. } => Some((name.as_str(), Vec::new())),
            _ => None,
        })
        .collect();
    assert_eq!(
        kinds,
        [
            ("p", vec!["x".to_owned()]),
            ("a", vec!["b".to_owned(), "c".to_owned()]),
            ("n", Vec::new()),
        ]
    );
}

// ====== test_parser_reads_borrow_arguments_with_field_paths ====== //
#[test]
fn test_parser_reads_borrow_arguments_with_field_paths() {
    let report = parse_source(
        "int main() { usa(&p.dati, &let p.altri.dati, &p); }",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let kinds: Vec<_> = report
        .program
        .expressions
        .iter()
        .map(|expression| &expression.kind)
        .collect();
    assert!(kinds.contains(&&ExpressionKind::SharedFieldAccess {
        name: "p".to_owned(),
        fields: vec!["dati".to_owned()]
    }));
    assert!(kinds.contains(&&ExpressionKind::MutableFieldAccess {
        name: "p".to_owned(),
        fields: vec!["altri".to_owned(), "dati".to_owned()]
    }));
    assert!(kinds.contains(&&ExpressionKind::SharedAccess("p".to_owned())));
}

// ====== test_parser_rejects_malformed_structs_with_exact_codes ====== //
#[test]
fn test_parser_rejects_malformed_structs_with_exact_codes() {
    for (source, code) in [
        ("struct Vuota { }", "E0117"),
        ("struct { int x; }", "E0101"),
        ("struct Punto int x; }", "E0107"),
        ("struct Punto { int x }", "E0104"),
        ("struct Punto { int x;", "E0108"),
        ("struct Punto { x; }", "E0102"),
        ("int main() { int z = a.; }", "E0101"),
        ("int main() { let p. = 1; }", "E0101"),
        ("int main() { usa(&p.); }", "E0101"),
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

// ====== test_parser_reserves_struct_and_recovers_after_bad_struct ====== //
#[test]
fn test_parser_reserves_struct_and_recovers_after_bad_struct() {
    let report = parse_source("int main() { int struct = 1; }", ParseLimits::default());
    assert!(!report.diagnostics.is_empty());
    let recovered = parse_source(
        "struct Rotta { int } function void dopo() {} int main() {}",
        ParseLimits::default(),
    );
    assert!(!recovered.diagnostics.is_empty());
    assert_eq!(recovered.program.functions.len(), 2);
}

// ====== test_parser_empty_struct_message_is_exact ====== //
#[test]
fn test_parser_empty_struct_message_is_exact() {
    let report = parse_source("struct Vuota { }", ParseLimits::default());
    assert_eq!(
        report.diagnostics[0].kind.describe_error(),
        (
            "E0117",
            "Una struct richiede almeno un campo.",
            "Dichiara almeno un campo, ad esempio int x;."
        )
    );
}
