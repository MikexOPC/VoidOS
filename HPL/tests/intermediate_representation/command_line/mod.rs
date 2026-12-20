use std::process::{Command, Stdio};

// ====== run_ir_command ====== //
fn run_ir_command(example: &str) -> std::process::Output {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/intermediate_representation")
        .join(example);
    Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("ir")
        .arg(path)
        .stdin(Stdio::null())
        .output()
        .expect("CLI avviabile")
}

// ====== test_cli_ir_produces_only_the_ir_dump ====== //
#[test]
fn test_cli_ir_produces_only_the_ir_dump() {
    let output = run_ir_command("function_sum.hpl");
    assert!(output.status.success(), "{:?}", output.stderr);
    assert!(output.stderr.is_empty());
    assert_eq!(
        output.stdout,
        include_bytes!("../../end_to_end/intermediate_representation/function_sum.ir")
    );
    assert_eq!(
        include_str!("../../end_to_end/intermediate_representation/function_sum.hpl"),
        include_str!("../../../examples/intermediate_representation/function_sum.hpl")
    );
}

// ====== test_cli_ir_never_executes_input_output_or_runtime_errors ====== //
#[test]
fn test_cli_ir_never_executes_input_output_or_runtime_errors() {
    let output = run_ir_command("input_not_executed.hpl");
    assert!(output.status.success(), "{:?}", output.stderr);
    assert!(output.stderr.is_empty());
    assert!(output.stdout.starts_with(b"HPL typed IR (experimental)\n"));
    assert!(String::from_utf8_lossy(&output.stdout).contains("Builtin(ReadInto)"));
}

// ====== test_cli_ir_errors_leave_stdout_empty ====== //
#[test]
fn test_cli_ir_errors_leave_stdout_empty() {
    let output = run_ir_command("unsupported_type.hpl");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    let diagnostic = String::from_utf8_lossy(&output.stderr);
    assert!(diagnostic.contains("errore[E0701]"));
    assert!(diagnostic.contains(":2:5"));
}

// ====== test_cli_ir_reports_missing_source ====== //
#[test]
fn test_cli_ir_reports_missing_source() {
    let output = run_ir_command("missing_source.hpl");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    assert!(String::from_utf8_lossy(&output.stderr).contains("errore[E0001]"));
}
