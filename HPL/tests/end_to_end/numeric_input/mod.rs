use std::io::Write;
use std::process::{Command, Stdio};

// ====== run_age_program ====== //
fn run_age_program(input: &[u8]) -> std::process::Output {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/numeric_input/age_program.hpl");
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
        .expect("input disponibile")
        .write_all(input)
        .expect("input scrivibile");
    child.wait_with_output().expect("CLI terminata")
}

// ====== test_run_command_reads_numeric_input_and_matches_golden_output ====== //
#[test]
fn test_run_command_reads_numeric_input_and_matches_golden_output() {
    let output = run_age_program(include_bytes!(
        "../../../examples/runtime/numeric_input/age_program.stdin"
    ));
    assert!(output.status.success(), "{:?}", output.stderr);
    assert!(output.stderr.is_empty());
    assert_eq!(
        output.stdout,
        include_bytes!("../../../examples/runtime/numeric_input/age_program.stdout")
    );
    assert_eq!(
        include_str!("age_program.hpl"),
        include_str!("../../../examples/runtime/numeric_input/age_program.hpl")
    );
}

// ====== test_run_command_reports_invalid_numeric_input_at_parser_call ====== //
#[test]
fn test_run_command_reports_invalid_numeric_input_at_parser_call() {
    let output = run_age_program(b"abc\n");
    assert!(!output.status.success());
    assert_eq!(output.stdout, b"Quanti anni hai? ");
    let diagnostic = String::from_utf8_lossy(&output.stderr);
    assert!(diagnostic.contains("errore[E0601]"));
    assert!(diagnostic.contains(":3:16"));
    assert!(diagnostic.contains("parse_int(getline())"));
}

// ====== test_run_command_distinguishes_range_error_from_format_error ====== //
#[test]
fn test_run_command_distinguishes_range_error_from_format_error() {
    let output = run_age_program(b"3000000000\n");
    assert!(!output.status.success());
    assert_eq!(output.stdout, b"Quanti anni hai? ");
    assert!(String::from_utf8_lossy(&output.stderr).contains("errore[E0602]"));
}
