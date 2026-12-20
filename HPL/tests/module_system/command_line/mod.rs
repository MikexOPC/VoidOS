use super::fixture::Fixture;
use std::path::PathBuf;
use std::process::Command;

// ====== test_module_example_executes_through_both_cli_engines ====== //
#[test]
fn test_module_example_executes_through_both_cli_engines() {
    let root = PathBuf::from(env!("CARGO_MANIFEST_DIR"));
    let expected = include_str!("../../end_to_end/modules/main.stdout");
    for location in [
        "examples/modules/main.hpl",
        "tests/end_to_end/modules/main.hpl",
    ] {
        for command in ["run", "run-ir"] {
            let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
                .arg(command)
                .arg(root.join(location))
                .current_dir(std::env::temp_dir())
                .output()
                .unwrap();
            assert!(
                output.status.success(),
                "{}",
                String::from_utf8_lossy(&output.stderr)
            );
            assert_eq!(
                String::from_utf8(output.stdout).unwrap(),
                expected.replace("\r\n", "\n")
            );
            assert!(output.stderr.is_empty());
        }
    }
}

// ====== test_module_cli_check_and_ir_do_not_execute_initializers ====== //
#[test]
fn test_module_cli_check_and_ir_do_not_execute_initializers() {
    let fixture = Fixture::create_files(
        "cli_check",
        &[
            ("main.hpl", "#use \"base.hpl\"; int main() {}"),
            ("base.hpl", "string testo = getline();"),
        ],
    );
    for command in ["check", "ir"] {
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .arg(command)
            .arg(fixture.directory.join("main.hpl"))
            .output()
            .unwrap();
        assert!(
            output.status.success(),
            "{}",
            String::from_utf8_lossy(&output.stderr)
        );
        assert!(output.stderr.is_empty());
    }
}

// ====== test_module_cli_lex_and_parse_stay_on_single_file ====== //
#[test]
fn test_module_cli_lex_and_parse_stay_on_single_file() {
    let fixture = Fixture::create_files(
        "cli_parse",
        &[(
            "main.hpl",
            "#use \"assente.hpl\"; public function void prova() {}",
        )],
    );
    for command in ["lex", "parse"] {
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .arg(command)
            .arg(fixture.directory.join("main.hpl"))
            .output()
            .unwrap();
        assert!(
            output.status.success(),
            "{}",
            String::from_utf8_lossy(&output.stderr)
        );
    }
}

// ====== test_module_cli_reports_errors_before_any_output ====== //
#[test]
fn test_module_cli_reports_errors_before_any_output() {
    let fixture = Fixture::create_files(
        "cli_failure",
        &[(
            "main.hpl",
            "#use \"assente.hpl\"; int main() { print(\"errato\"); }",
        )],
    );
    for command in ["check", "ir", "run", "run-ir"] {
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .arg(command)
            .arg(fixture.directory.join("main.hpl"))
            .output()
            .unwrap();
        assert!(!output.status.success());
        assert!(output.stdout.is_empty());
        assert!(String::from_utf8_lossy(&output.stderr).contains("main.hpl:1:1: errore[E0805]"));
    }
}
