use super::super::fixture::{Fixture, compare_execution};
use language_compiler::module_system::ProjectLimits;
use language_compiler::runtime::RuntimeLimits;

// ====== test_modules_render_original_line_for_static_error ====== //
#[test]
fn test_modules_render_original_line_for_static_error() {
    let fixture = Fixture::create_files(
        "static_error",
        &[
            ("main.hpl", "#use \"base.hpl\"; int main() {}"),
            (
                "base.hpl",
                "public function prova(): int {\n    return mancante;\n}",
            ),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    let rendered = fixture.render_errors(&project);
    assert!(
        rendered.starts_with("<project>/base.hpl:2:12: errore[E0204]:"),
        "{rendered}"
    );
    assert!(rendered.contains("    return mancante;\n           ^\nSuggerimento:"));
    assert!(!rendered.contains('@'));
}

// ====== test_modules_render_runtime_error_inside_imported_function ====== //
#[test]
fn test_modules_render_runtime_error_inside_imported_function() {
    let fixture = Fixture::create_files(
        "runtime_error",
        &[
            ("main.hpl", "#use \"base.hpl\"; int main() { prova(); }"),
            (
                "base.hpl",
                "public function prova(): int {\n    return 1 / 0;\n}",
            ),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    let observed = compare_execution(&project, b"", RuntimeLimits::default());
    assert_eq!(
        observed.report.diagnostics[0].kind.describe_error().0,
        "E0404"
    );
    let rendered = project.render_error(&observed.report.diagnostics[0]);
    assert!(rendered.contains("base.hpl:2:"));
    assert!(rendered.contains("    return 1 / 0;"));
}

// ====== test_modules_preserve_uninitialized_global_runtime_errors ====== //
#[test]
fn test_modules_preserve_uninitialized_global_runtime_errors() {
    let fixture = Fixture::create_files(
        "uninitialized",
        &[
            ("main.hpl", "#use \"base.hpl\"; int main() {}"),
            (
                "base.hpl",
                "int primo = leggi(); int secondo = 12; function leggi(): int { return secondo; }",
            ),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    let observed = compare_execution(&project, b"", RuntimeLimits::default());
    assert_eq!(
        observed.report.diagnostics[0].kind.describe_error().0,
        "E0408"
    );
}

// ====== test_modules_never_execute_initializers_when_checking ====== //
#[test]
fn test_modules_never_execute_initializers_when_checking() {
    let fixture = Fixture::create_files(
        "check_no_execution",
        &[
            ("main.hpl", "#use \"base.hpl\"; int main() {}"),
            ("base.hpl", "string testo = getline();"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert!(project.read_diagnostics().is_empty());
    assert!(
        project
            .lower_program(Default::default())
            .diagnostics
            .is_empty()
    );
}

// ====== test_modules_static_errors_prevent_all_io ====== //
#[test]
fn test_modules_static_errors_prevent_all_io() {
    let fixture = Fixture::create_files(
        "static_no_io",
        &[
            (
                "main.hpl",
                "#use \"base.hpl\"; int main() { print(\"errato\"); }",
            ),
            (
                "base.hpl",
                "string testo = getline(); function prova(): int { return sconosciuto; }",
            ),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    let observed = compare_execution(&project, b"riga\n", RuntimeLimits::default());
    assert!(!observed.report.diagnostics.is_empty());
    assert!(observed.written.is_empty());
    assert_eq!(observed.consumed, 0);
}
