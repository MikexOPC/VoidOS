use super::super::fixture::Fixture;
use language_compiler::diagnostics::{ErrorKind, ModuleError};
use language_compiler::module_system::ProjectLimits;

// ====== test_modules_reject_invalid_path_forms ====== //
#[test]
fn test_modules_reject_invalid_path_forms() {
    for (index, path) in [
        "",
        "../base.hpl",
        "/base.hpl",
        "C:/base.hpl",
        "base.txt",
        "cartella\\base.hpl",
        "base.hpl:stream.hpl",
    ]
    .iter()
    .enumerate()
    {
        let source = format!("#use \"{path}\"; int main() {{}}");
        let fixture =
            Fixture::create_files(&format!("invalid_path_{index}"), &[("main.hpl", &source)]);
        let project = fixture.load_program(ProjectLimits::default());
        assert_eq!(
            project.read_diagnostics()[0].kind,
            ErrorKind::Module(ModuleError::InvalidPath)
        );
    }
}

// ====== test_modules_reject_missing_files_and_directories ====== //
#[test]
fn test_modules_reject_missing_files_and_directories() {
    let fixture = Fixture::create_files(
        "missing_module",
        &[("main.hpl", "#use \"assente.hpl\"; int main() {}")],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::ReadModule)
    );
    std::fs::create_dir_all(fixture.directory.join("assente.hpl")).unwrap();
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::ReadModule)
    );
}

// ====== test_modules_report_utf8_error_in_original_file ====== //
#[test]
fn test_modules_report_utf8_error_in_original_file() {
    let fixture = Fixture::create_files(
        "encoding",
        &[("main.hpl", "#use \"base.hpl\"; int main() {}")],
    );
    std::fs::write(fixture.directory.join("base.hpl"), [255, 254]).unwrap();
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::InvalidEncoding
    );
    assert!(
        fixture
            .render_errors(&project)
            .starts_with("<project>/base.hpl:1:1:")
    );
}

// ====== test_modules_report_cycle_with_original_import_chain ====== //
#[test]
fn test_modules_report_cycle_with_original_import_chain() {
    let fixture = Fixture::create_files(
        "cycle",
        &[
            ("main.hpl", "#use \"base.hpl\"; int main() {}"),
            ("base.hpl", "#use \"main.hpl\";"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::Cycle)
    );
    assert!(
        fixture
            .render_errors(&project)
            .contains("Catena: <project>/main.hpl -> <project>/base.hpl -> <project>/main.hpl")
    );
}

// ====== test_modules_reject_imported_entry_point ====== //
#[test]
fn test_modules_reject_imported_entry_point() {
    let fixture = Fixture::create_files(
        "imported_main",
        &[
            ("main.hpl", "#use \"base.hpl\"; int main() {}"),
            ("base.hpl", "int main() {}"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::ImportedMain)
    );
    assert!(
        fixture
            .render_errors(&project)
            .starts_with("<project>/base.hpl:1:1:")
    );
}

// ====== test_modules_report_multiple_file_errors_up_to_global_limit ====== //
#[test]
fn test_modules_report_multiple_file_errors_up_to_global_limit() {
    let fixture = Fixture::create_files(
        "multiple_errors",
        &[
            (
                "main.hpl",
                "#use \"primo.hpl\"; #use \"secondo.hpl\"; int main() {}",
            ),
            ("primo.hpl", "@"),
            ("secondo.hpl", "@"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(project.read_diagnostics().len(), 2);
    assert!(fixture.render_errors(&project).contains("primo.hpl:1:1:"));
    assert!(fixture.render_errors(&project).contains("secondo.hpl:1:1:"));
    let mut limits = ProjectLimits::default();
    limits.parsing.maximum_errors = 1;
    assert_eq!(fixture.load_program(limits).read_diagnostics().len(), 1);
}
