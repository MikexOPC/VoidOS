use super::super::fixture::{Fixture, assert_output};
use language_compiler::diagnostics::{ErrorKind, ModuleError};
use language_compiler::module_system::ProjectLimits;

// ====== test_modules_reject_direct_self_import ====== //
#[test]
fn test_modules_reject_direct_self_import() {
    let fixture = Fixture::create_files(
        "self_import",
        &[("main.hpl", "#use \"main.hpl\"; int main() {}")],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::Cycle)
    );
    assert!(
        fixture
            .render_errors(&project)
            .contains("Catena: <project>/main.hpl -> <project>/main.hpl")
    );
}

// ====== test_modules_preserve_bom_unicode_and_crlf_positions ====== //
#[test]
fn test_modules_preserve_bom_unicode_and_crlf_positions() {
    let fixture = Fixture::create_files(
        "unicode_positions",
        &[
            ("main.hpl", "#use \"base.hpl\"; int main() {}"),
            (
                "base.hpl",
                "\u{feff}// caffè\r\npublic function prova(): int { return sconosciuto; }\r\n",
            ),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert!(
        fixture
            .render_errors(&project)
            .contains("base.hpl:2:39: errore[E0204]"),
        "{}",
        fixture.render_errors(&project)
    );
    assert!(
        fixture
            .render_errors(&project)
            .contains("return sconosciuto;")
    );
}

// ====== test_modules_reject_deep_graph_without_host_recursion ====== //
#[test]
fn test_modules_reject_deep_graph_without_host_recursion() {
    let mut sources = vec![(
        "main.hpl".to_owned(),
        "#use \"file_1.hpl\"; int main() {}".to_owned(),
    )];
    for index in 1..33 {
        sources.push((
            format!("file_{index}.hpl"),
            format!("#use \"file_{}.hpl\";", index + 1),
        ));
    }
    sources.push(("file_33.hpl".to_owned(), String::new()));
    let borrowed: Vec<_> = sources
        .iter()
        .map(|(path, source)| (path.as_str(), source.as_str()))
        .collect();
    let fixture = Fixture::create_files("deep_graph", &borrowed);
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::ResourceLimit)
    );
}

// ====== test_windows_modules_deduplicate_different_path_casing ====== //
#[cfg(windows)]
#[test]
fn test_windows_modules_deduplicate_different_path_casing() {
    let fixture = Fixture::create_files(
        "case_paths",
        &[
            (
                "main.hpl",
                "#use \"base.hpl\"; #use \"BASE.hpl\"; int main() { print(\"%d\", valore()); }",
            ),
            ("base.hpl", "public function valore(): int { return 42; }"),
        ],
    );
    assert_output(&fixture, "42");
}

// ====== create_junction ====== //
#[cfg(windows)]
fn create_junction(link: &std::path::Path, target: &std::path::Path) {
    use std::os::windows::process::CommandExt;
    const CREATE_NO_WINDOW: u32 = 0x08000000;
    let output = std::process::Command::new("cmd.exe")
        .args(["/d", "/c", "mklink", "/J"])
        .arg(link.to_string_lossy().replace('/', "\\"))
        .arg(target.to_string_lossy().replace('/', "\\"))
        .creation_flags(CREATE_NO_WINDOW)
        .output()
        .unwrap();
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
}

// ====== test_windows_modules_reject_junction_outside_project ====== //
#[cfg(windows)]
#[test]
fn test_windows_modules_reject_junction_outside_project() {
    let fixture = Fixture::create_files(
        "outside_junction",
        &[("main.hpl", "#use \"link/base.hpl\"; int main() {}")],
    );
    let outside = Fixture::create_files(
        "outside_target",
        &[("base.hpl", "public function void prova() {}")],
    );
    create_junction(&fixture.directory.join("link"), &outside.directory);
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::InvalidPath)
    );
}
