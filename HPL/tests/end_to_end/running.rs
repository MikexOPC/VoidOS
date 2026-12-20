use std::process::Command;
#[path = "conversions/mod.rs"]
mod conversions;
#[path = "exit_codes/mod.rs"]
mod exit_codes;
#[path = "input_output/mod.rs"]
mod input_output;
#[path = "numeric_input/mod.rs"]
mod numeric_input;
#[path = "typed_input/mod.rs"]
mod typed_input;

// ====== test_run_command_executes_first_program ====== //
#[test]
fn test_run_command_executes_first_program() {
    let path =
        std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/runtime/first_program.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("run")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(output.status.success());
    assert!(output.stderr.is_empty());
    assert_eq!(
        String::from_utf8_lossy(&output.stdout),
        include_str!("../../examples/runtime/first_program.stdout")
    );
}

// ====== test_run_command_reports_missing_source ====== //
#[test]
fn test_run_command_reports_missing_source() {
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .args(["run", "missing_source.hpl"])
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    assert!(String::from_utf8_lossy(&output.stderr).contains("E0001"));
}
