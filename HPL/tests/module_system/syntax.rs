use language_compiler::diagnostics::{ErrorKind, ModuleError};
use language_compiler::parser::{ParseLimits, parse_source};
use language_compiler::semantic_analysis::analyze_source;

// ====== test_parser_preserves_imports_and_public_functions ====== //
#[test]
fn test_parser_preserves_imports_and_public_functions() {
    let source =
        "#use \"calcoli.hpl\";\npublic function doppio(int numero): int { return numero * 2; }";
    let report = parse_source(source, ParseLimits::default());
    assert!(report.diagnostics.is_empty());
    assert_eq!(report.program.imports[0].path, "calcoli.hpl");
    assert_eq!(report.program.imports[0].span.start.line_number, 1);
    assert!(report.program.functions[0].is_public);
    assert_eq!(report.program.functions[0].span.start.column_number, 1);
    assert_eq!(report.program.functions[0].parameters[0].name, "numero");
}

// ====== test_parser_rejects_late_imports ====== //
#[test]
fn test_parser_rejects_late_imports() {
    for source in [
        "int numero = 0; #use \"calcoli.hpl\";",
        "function void prova() {} #use \"calcoli.hpl\";",
    ] {
        let report = parse_source(source, ParseLimits::default());
        assert_eq!(
            report.diagnostics[0].kind,
            ErrorKind::Module(ModuleError::ImportOrder)
        );
    }
}

// ====== test_parser_rejects_invalid_directives_and_public_declarations ====== //
#[test]
fn test_parser_rejects_invalid_directives_and_public_declarations() {
    for (source, expected) in [
        ("#use 12;", ModuleError::Directive),
        ("#unknown \"calcoli.hpl\";", ModuleError::Directive),
        ("public int main() {}", ModuleError::PublicDeclaration),
        ("public int numero = 0;", ModuleError::PublicDeclaration),
        (
            "public public function void prova() {}",
            ModuleError::PublicDeclaration,
        ),
    ] {
        let report = parse_source(source, ParseLimits::default());
        assert_eq!(report.diagnostics[0].kind, ErrorKind::Module(expected));
    }
}

// ====== test_parser_requires_import_semicolon ====== //
#[test]
fn test_parser_requires_import_semicolon() {
    let report = parse_source("#use \"calcoli.hpl\" int main() {}", ParseLimits::default());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0104");
}

// ====== test_source_only_analysis_never_reads_imports ====== //
#[test]
fn test_source_only_analysis_never_reads_imports() {
    let report = analyze_source(
        "#use \"assente.hpl\"; int main() {}",
        ParseLimits::default(),
    );
    assert_eq!(
        report.diagnostics[0].kind,
        ErrorKind::Module(ModuleError::FileContext)
    );
}

// ====== test_source_analysis_preserves_parser_errors_before_file_context ====== //
#[test]
fn test_source_analysis_preserves_parser_errors_before_file_context() {
    let report = analyze_source("#use \"base.hpl\"; int numero = ;", ParseLimits::default());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0103");
}

// ====== test_parser_recovers_after_invalid_directive ====== //
#[test]
fn test_parser_recovers_after_invalid_directive() {
    let report = parse_source(
        "#use 12; public function void prova() {} int main() {}",
        ParseLimits::default(),
    );
    assert_eq!(report.diagnostics.len(), 1);
    assert_eq!(report.program.functions.len(), 2);
}

// ====== test_module_parser_handles_truncations_and_hostile_prefixes ====== //
#[test]
fn test_module_parser_handles_truncations_and_hostile_prefixes() {
    let source =
        "#use \"calcoli.hpl\"; public function doppio(int numero): int { return numero * 2; }";
    for boundary in 0..=source.len() {
        let report = parse_source(&source[..boundary], ParseLimits::default());
        assert!(report.diagnostics.len() <= 20);
    }
    for prefix in [
        "#".repeat(1000),
        "public ".repeat(1000),
        "/*".to_owned(),
        "\0".repeat(20),
    ] {
        let report = parse_source(&prefix, ParseLimits::default());
        assert!(report.diagnostics.len() <= 20);
    }
}

// ====== test_modules_carry_structs_from_dependencies_with_original_positions ====== //
#[test]
fn test_modules_carry_structs_from_dependencies_with_original_positions() {
    use super::fixture::Fixture;
    use language_compiler::module_system::ProjectLimits;
    let fixture = Fixture::create_files(
        "struct_dependency",
        &[
            ("main.hpl", "#use \"geometria.hpl\";\nint main() { }"),
            ("geometria.hpl", "\npublic struct Punto { int x; int x; }"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    let rendered = fixture.render_errors(&project);
    assert!(
        rendered.contains("<project>/geometria.hpl:2:30: errore[E1102]"),
        "{rendered}"
    );
}
