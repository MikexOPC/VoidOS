use super::super::fixture::Fixture;
use language_compiler::diagnostics::{ErrorKind, ModuleError};
use language_compiler::module_system::ProjectLimits;

// ====== test_modules_enforce_file_limit_and_accept_default_boundary ====== //
#[test]
fn test_modules_enforce_file_limit_and_accept_default_boundary() {
    let mut sources = Vec::new();
    let mut main = String::new();
    for index in 1..128 {
        let name = format!("file_{index}.hpl");
        main.push_str(&format!("#use \"{name}\";\n"));
        sources.push((name, "function void privata() {}".to_owned()));
    }
    main.push_str("int main() {}");
    sources.push(("main.hpl".to_owned(), main));
    let borrowed: Vec<_> = sources
        .iter()
        .map(|(path, source)| (path.as_str(), source.as_str()))
        .collect();
    let fixture = Fixture::create_files("file_limit", &borrowed);
    assert!(
        fixture
            .load_program(ProjectLimits::default())
            .read_diagnostics()
            .is_empty()
    );
    let project = fixture.load_program(ProjectLimits {
        maximum_files: 127,
        ..ProjectLimits::default()
    });
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::ResourceLimit)
    );
}

// ====== test_modules_check_depth_of_previously_loaded_dependencies ====== //
#[test]
fn test_modules_check_depth_of_previously_loaded_dependencies() {
    let fixture = Fixture::create_files(
        "shared_depth",
        &[
            (
                "main.hpl",
                "#use \"base.hpl\"; #use \"ponte.hpl\"; int main() {}",
            ),
            ("base.hpl", ""),
            ("ponte.hpl", "#use \"base.hpl\";"),
        ],
    );
    assert!(
        fixture
            .load_program(ProjectLimits {
                maximum_depth: 3,
                ..ProjectLimits::default()
            })
            .read_diagnostics()
            .is_empty()
    );
    let project = fixture.load_program(ProjectLimits {
        maximum_depth: 2,
        ..ProjectLimits::default()
    });
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::ResourceLimit)
    );
}

// ====== test_modules_reject_zero_file_and_depth_budgets ====== //
#[test]
fn test_modules_reject_zero_file_and_depth_budgets() {
    let fixture = Fixture::create_files("zero_limits", &[("main.hpl", "int main() {}")]);
    for limits in [
        ProjectLimits {
            maximum_files: 0,
            ..ProjectLimits::default()
        },
        ProjectLimits {
            maximum_depth: 0,
            ..ProjectLimits::default()
        },
    ] {
        assert_eq!(
            fixture.load_program(limits).read_diagnostics()[0].kind,
            ErrorKind::Module(ModuleError::ResourceLimit)
        );
    }
}
