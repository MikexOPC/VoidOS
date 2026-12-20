use std::process::Command;

// ====== test_check_command_rejects_incompatible_types ====== //
#[test]
fn test_check_command_rejects_incompatible_types() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/fixtures/typing/invalid_types.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    let diagnostics = String::from_utf8_lossy(&output.stderr);
    assert!(diagnostics.contains("E0215"));
    assert!(diagnostics.contains("E0217"));
}

// ====== test_check_command_accepts_primitive_type_example ====== //
#[test]
fn test_check_command_accepts_primitive_type_example() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/semantic_analysis/typing/primitive_types.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(output.status.success());
    assert!(output.stderr.is_empty());
}
