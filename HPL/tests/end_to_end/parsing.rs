use std::process::Command;

// ====== test_command_line_parses_versioned_program ====== //
#[test]
fn test_command_line_parses_versioned_program() {
    let path =
        std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/parser/control_flow.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("parse")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    assert!(String::from_utf8_lossy(&output.stdout).contains("For"));
    assert!(output.stderr.is_empty());
}

// ====== test_command_line_rejects_invalid_syntax_without_printing_ast ====== //
#[test]
fn test_command_line_rejects_invalid_syntax_without_printing_ast() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/parser/fixtures/missing_semicolon.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("parse")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    assert!(String::from_utf8_lossy(&output.stderr).contains("E0104"));
}
