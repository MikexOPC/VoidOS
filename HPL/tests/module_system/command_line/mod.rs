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

// ====== standard_text_engines ====== //

#[test]
fn standard_text_engines() {
    let source = r#"
        #use "std/text/utf8.hpl";
        #use "std/text/strings.hpl";
        int main() {
            string s = str_concat("è a", int_to_str(42));
            print("%d %d %d %s", str_len(s), utf8_count(s), text_word_count(s), str_slice(s, 3, 6));
            return 0;
        }
    "#;
    let files = Fixture::create_files("standard_text", &[("main.hpl", source)]);
    for engine in ["run", "run-ir"] {
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .env(
                "HPL_STD_ROOT",
                PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("std"),
            )
            .arg(engine)
            .arg(files.directory.join("main.hpl"))
            .output()
            .unwrap();
        assert!(
            output.status.success(),
            "{}",
            String::from_utf8_lossy(&output.stderr)
        );
        assert_eq!(output.stdout, b"6 5 2 a42");
    }
}

// ====== standard_imports ====== //

#[test]
fn standard_imports() {
    let files = Fixture::create_files(
        "standard_imports",
        &[
            (
                "app/main.hpl",
                r#"#use "sub/item.hpl"; int main() { return item(); }"#,
            ),
            (
                "app/sub/item.hpl",
                r#"#use "std/core/value.hpl"; public function item(): int { return value(); }"#,
            ),
            ("app/sub/std/core/value.hpl", "invalid"),
            (
                "library/core/value.hpl",
                r#"#use "inner.hpl"; public function value(): int { return inner(); }"#,
            ),
            (
                "library/core/inner.hpl",
                "public function inner(): int { return 0; }",
            ),
        ],
    );
    for command in ["run", "run-ir"] {
        let mut compiler = Command::new(env!("CARGO_BIN_EXE_hplc"));
        compiler
            .arg(command)
            .arg(files.directory.join("app/main.hpl"));
        let output = compiler
            .env("HPL_STD_ROOT", files.directory.join("library"))
            .output()
            .unwrap();
        assert!(
            output.status.success(),
            "{}",
            String::from_utf8_lossy(&output.stderr)
        );
        assert!(
            !compiler
                .env("HPL_STD_ROOT", "relative")
                .output()
                .unwrap()
                .status
                .success()
        );
        assert!(
            !compiler
                .env_remove("HPL_STD_ROOT")
                .output()
                .unwrap()
                .status
                .success()
        );
    }
}
