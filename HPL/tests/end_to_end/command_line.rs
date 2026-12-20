use std::process::Command;

// ====== test_command_line_lexes_versioned_examples ====== //
#[test]
fn test_command_line_lexes_versioned_examples() {
    for example in ["basic_program.hpl", "functions_and_loop.hpl"] {
        let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
            .join("examples/lexer")
            .join(example);
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .arg("lex")
            .arg(path)
            .output()
            .expect("CLI avviabile");
        assert!(output.status.success());
        assert!(output.stderr.is_empty());
        assert!(String::from_utf8_lossy(&output.stdout).contains("Keyword"));
    }
}

// ====== test_command_line_reports_hplc_help ====== //
#[test]
fn test_command_line_reports_hplc_help() {
    for arguments in [vec![], vec!["--help"]] {
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .args(arguments)
            .output()
            .expect("CLI avviabile");
        assert!(output.status.success());
        assert!(output.stderr.is_empty());
        let help_text = String::from_utf8_lossy(&output.stdout);
        for command in [
            "lex",
            "parse",
            "check",
            "ir",
            "build",
            "run",
            "run-ir",
            "--help",
            "--version",
        ] {
            assert!(help_text.contains(&format!("hplc {command}")));
        }
        assert!(help_text.contains("Build genera LLVM IR"));
        assert!(help_text.contains("int=i32, i8, u8, i16, u16, i32, u32, i64, u64"));
        assert!(
            help_text.contains("float, double, char, enum/when, buffer, list<T>, struct e array")
        );
        assert!(help_text.contains("seguono #use; lex e parse leggono un solo file"));
        assert!(!help_text.contains("language_compiler"));
    }
}

// ====== test_command_line_reports_hplc_version ====== //
#[test]
fn test_command_line_reports_hplc_version() {
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("--version")
        .output()
        .expect("CLI avviabile");
    assert!(output.status.success());
    assert!(output.stderr.is_empty());
    assert_eq!(
        output.stdout,
        concat!("hplc ", env!("CARGO_PKG_VERSION"), "\n").as_bytes()
    );
}

// ====== test_command_line_rejects_unknown_and_extra_arguments ====== //
#[test]
fn test_command_line_rejects_unknown_and_extra_arguments() {
    for arguments in [
        vec!["sconosciuto"],
        vec!["--help", "extra"],
        vec!["lex"],
        vec!["lex", "file", "extra"],
    ] {
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .args(arguments)
            .output()
            .expect("CLI avviabile");
        assert!(!output.status.success());
        assert_eq!(
            String::from_utf8_lossy(&output.stderr),
            "Argomenti non validi. Usa --help.\n"
        );
    }
}

// ====== test_command_line_reports_missing_source ====== //
#[test]
fn test_command_line_reports_missing_source() {
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .args(["lex", "missing_source.hpl"])
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(String::from_utf8_lossy(&output.stderr).contains("errore[E0001]"));
}
