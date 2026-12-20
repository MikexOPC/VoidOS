use std::io::Write;
use std::process::{Command, Stdio};

// ====== run_typed_input_program ====== //
fn run_typed_input_program(input: &[u8]) -> std::process::Output {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/typed_input/double_program.hpl");
    let mut child = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("run")
        .arg(path)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .expect("CLI avviabile");
    child.stdin.take().unwrap().write_all(input).unwrap();
    child.wait_with_output().expect("CLI terminata")
}

// ====== test_cli_executes_typed_input_example ====== //
#[test]
fn test_cli_executes_typed_input_example() {
    let output = run_typed_input_program(include_bytes!(
        "../../../examples/runtime/typed_input/double_program.stdin"
    ));
    assert!(output.status.success(), "{:?}", output.stderr);
    assert!(output.stderr.is_empty());
    assert_eq!(
        output.stdout,
        include_bytes!("../../../examples/runtime/typed_input/double_program.stdout")
    );
    assert_eq!(
        include_str!("double_program.hpl"),
        include_str!("../../../examples/runtime/typed_input/double_program.hpl")
    );
}

// ====== test_cli_typed_input_reports_errors_at_getline ====== //
#[test]
fn test_cli_typed_input_reports_errors_at_getline() {
    for (input, code) in [
        (b"abc\n".as_slice(), "E0601"),
        (b"3000000000\n", "E0602"),
        (b"", "E0501"),
    ] {
        let output = run_typed_input_program(input);
        assert!(!output.status.success());
        assert_eq!(output.stdout, b"Inserisci un numero: ");
        let diagnostic = String::from_utf8_lossy(&output.stderr);
        assert!(diagnostic.contains(code));
        assert!(diagnostic.contains(":4:5"));
        assert!(diagnostic.contains("getline(&let numero)"));
    }
}

// ====== test_cli_typed_input_check_does_not_require_stdin ====== //
#[test]
fn test_cli_typed_input_check_does_not_require_stdin() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/runtime/typed_input/double_program.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .stdin(Stdio::null())
        .output()
        .unwrap();
    assert!(output.status.success(), "{:?}", output.stderr);
}
