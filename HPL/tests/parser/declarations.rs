use language_compiler::abstract_syntax_tree::{ParameterAccess, StatementKind};
use language_compiler::parser::{ParseLimits, parse_source};

// ====== test_parser_preserves_function_parameter_and_return_types ====== //
#[test]
fn test_parser_preserves_function_parameter_and_return_types() {
    let report = parse_source(
        "function somma(int primo: i64, int secondo): i64 { return primo; }",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty());
    let function = &report.program.functions[0];
    assert_eq!(function.return_type, "i64");
    assert_eq!(function.parameters[0].declared_type, "i64");
    assert_eq!(function.parameters[1].declared_type, "i32");
}

// ====== test_parser_preserves_const_globals_and_assignments ====== //
#[test]
fn test_parser_preserves_const_globals_and_assignments() {
    let report = parse_source(
        "const int limite = 10; int main() { int numero = 1; let numero = 2; numero++; }",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty());
    let global = report.program.global_variables[0];
    assert!(
        matches!(&report.program.statements[global].kind, StatementKind::Variable(declaration) if declaration.is_constant)
    );
    assert!(
        report
            .program
            .statements
            .iter()
            .any(|statement| matches!(statement.kind, StatementKind::Assign { .. }))
    );
    assert!(
        report
            .program
            .statements
            .iter()
            .any(|statement| matches!(statement.kind, StatementKind::Increment(_)))
    );
}

// ====== test_parser_recognizes_void_and_empty_return ====== //
#[test]
fn test_parser_recognizes_void_and_empty_return() {
    let report = parse_source(
        "function void saluta() { print(\"ciao\\n\"); return; } int main() {}",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty());
    assert_eq!(report.program.functions[0].return_type, "void");
    assert!(
        report
            .program
            .statements
            .iter()
            .any(|statement| statement.kind == StatementKind::Return(None))
    );
}

// ====== test_parser_reports_missing_function_result ====== //
#[test]
fn test_parser_reports_missing_function_result() {
    let report = parse_source("function saluta() {}", ParseLimits::default());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0110");
}

// ====== test_parser_does_not_claim_semantic_validation ====== //
#[test]
fn test_parser_does_not_claim_semantic_validation() {
    let report = parse_source("int main() {} int main() {}", ParseLimits::default());
    assert!(report.diagnostics.is_empty());
    assert_eq!(report.program.functions.len(), 2);
}

// ====== test_parser_preserves_reference_parameter_access ====== //
#[test]
fn test_parser_preserves_reference_parameter_access() {
    let report = parse_source(
        "function void riempi(&let buffer dati, &buffer origine, int valore: u8, buffer proprio) {} int main() {}",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let parameters = &report.program.functions[0].parameters;
    let accesses: Vec<_> = parameters
        .iter()
        .map(|parameter| parameter.access)
        .collect();
    assert_eq!(
        accesses,
        [
            ParameterAccess::Exclusive,
            ParameterAccess::Shared,
            ParameterAccess::Value,
            ParameterAccess::Value
        ]
    );
    let types: Vec<_> = parameters
        .iter()
        .map(|parameter| parameter.declared_type.as_str())
        .collect();
    assert_eq!(types, ["buffer", "buffer", "u8", "buffer"]);
}

// ====== test_parser_recognizes_buffer_declarations_and_const ====== //
#[test]
fn test_parser_recognizes_buffer_declarations_and_const() {
    let report = parse_source(
        "int main() { buffer dati = buffer_new(4); const buffer fisso = buffer_new(1); }",
        ParseLimits::default(),
    );
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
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
    assert_eq!(declared, [("buffer", false), ("buffer", true)]);
}
