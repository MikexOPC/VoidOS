use std::io::Write;
use std::process::{Command, Stdio};

// ====== test_run_command_reads_input_and_matches_golden_output ====== //
#[test]
fn test_run_command_reads_input_and_matches_golden_output() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/input_output/interactive_program.hpl");
    let mut child = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("run")
        .arg(path)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .expect("CLI avviabile");
    child
        .stdin
        .take()
        .expect("stdin disponibile")
        .write_all(include_bytes!(
            "../../../examples/runtime/interactive_program.stdin"
        ))
        .expect("input scrivibile");
    let output = child.wait_with_output().expect("CLI terminata");
    assert!(output.status.success(), "{:?}", output.stderr);
    assert!(output.stderr.is_empty());
    assert_eq!(
        output.stdout,
        include_bytes!("../../../examples/runtime/interactive_program.stdout")
    );
}

// ====== test_check_command_does_not_request_input ====== //
#[test]
fn test_check_command_does_not_request_input() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/runtime/interactive_program.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .stdin(Stdio::null())
        .output()
        .expect("CLI avviabile");
    assert!(output.status.success());
    assert!(output.stderr.is_empty());
    assert!(!String::from_utf8_lossy(&output.stdout).contains("Come ti chiami?"));
}

// ====== test_interactive_example_matches_end_to_end_fixture ====== //
#[test]
fn test_interactive_example_matches_end_to_end_fixture() {
    assert_eq!(
        include_str!("interactive_program.hpl"),
        include_str!("../../../examples/runtime/interactive_program.hpl")
    );
}
