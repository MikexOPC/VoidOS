use std::process::Command;

// ====== test_check_command_reports_initial_success ====== //
#[test]
fn test_check_command_reports_initial_success() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/semantic_analysis/valid_loops.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(output.status.success());
    assert_eq!(
        String::from_utf8_lossy(&output.stdout),
        "Controlli iniziali superati (controllo dei tipi parziale).\n"
    );
}

// ====== test_check_command_rejects_invalid_loop_exits ====== //
#[test]
fn test_check_command_rejects_invalid_loop_exits() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/fixtures/invalid_loops.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    assert!(String::from_utf8_lossy(&output.stderr).contains("E0202"));
    assert!(String::from_utf8_lossy(&output.stderr).contains("E0203"));
}

// ====== test_check_command_rejects_const_modification ====== //
#[test]
fn test_check_command_rejects_const_modification() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/fixtures/invalid_const.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(String::from_utf8_lossy(&output.stderr).contains("E0206"));
}

// ====== test_check_command_rejects_numeric_condition ====== //
#[test]
fn test_check_command_rejects_numeric_condition() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/fixtures/invalid_condition.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    assert!(String::from_utf8_lossy(&output.stderr).contains("E0207"));
}

// ====== test_check_command_accepts_boolean_example ====== //
#[test]
fn test_check_command_accepts_boolean_example() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/semantic_analysis/boolean_conditions.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(output.status.success());
    assert!(output.stderr.is_empty());
}

// ====== test_check_command_rejects_invalid_returns ====== //
#[test]
fn test_check_command_rejects_invalid_returns() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/fixtures/invalid_return.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    let diagnostic = String::from_utf8_lossy(&output.stderr);
    assert!(diagnostic.contains("E0209"));
    assert!(diagnostic.contains("E0210"));
}

// ====== test_check_command_accepts_return_example ====== //
#[test]
fn test_check_command_accepts_return_example() {
    for example in ["function_returns.hpl", "return_paths.hpl"] {
        let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
            .join("examples/semantic_analysis")
            .join(example);
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .arg("check")
            .arg(path)
            .output()
            .expect("CLI avviabile");
        assert!(output.status.success());
        assert!(output.stderr.is_empty());
    }
}

// ====== test_check_command_rejects_missing_return_path ====== //
#[test]
fn test_check_command_rejects_missing_return_path() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/fixtures/missing_return.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(String::from_utf8_lossy(&output.stderr).contains("E0211"));
}
