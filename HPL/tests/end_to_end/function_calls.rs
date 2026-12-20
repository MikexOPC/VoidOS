use std::process::Command;

// ====== test_check_command_rejects_invalid_calls ====== //
#[test]
fn test_check_command_rejects_invalid_calls() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/fixtures/invalid_call.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    let diagnostics = String::from_utf8_lossy(&output.stderr);
    assert!(diagnostics.contains("E0213"));
    assert!(diagnostics.contains("E0214"));
}

// ====== test_check_command_accepts_call_example ====== //
#[test]
fn test_check_command_accepts_call_example() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/semantic_analysis/function_calls.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(output.status.success());
    assert!(output.stderr.is_empty());
}
