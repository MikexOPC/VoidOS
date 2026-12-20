use std::io::Write;
use std::process::{Command, Stdio};

// ====== execute_command ====== //
fn execute_command(command: &str, input: &[u8]) -> std::process::Output {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/ir_execution/interactive_double.hpl");
    let mut child = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg(command)
        .arg(path)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .unwrap();
    child.stdin.take().unwrap().write_all(input).unwrap();
    child.wait_with_output().unwrap()
}

// ====== test_cli_run_ir_executes_interactive_example ====== //
#[test]
fn test_cli_run_ir_executes_interactive_example() {
    let output = execute_command(
        "run-ir",
        include_bytes!("../../../../examples/ir_execution/interactive_double.stdin"),
    );
    assert!(output.status.success(), "{:?}", output.stderr);
    assert!(output.stderr.is_empty());
    assert_eq!(
        output.stdout,
        include_bytes!("../../../../examples/ir_execution/interactive_double.stdout")
    );
    assert_eq!(
        include_str!("../../../end_to_end/ir_execution/interactive_double.hpl"),
        include_str!("../../../../examples/ir_execution/interactive_double.hpl")
    );
}

// ====== test_cli_engines_match_stdout_stderr_and_exit_status ====== //
#[test]
fn test_cli_engines_match_stdout_stderr_and_exit_status() {
    for input in [b"12\n".as_slice(), b"abc\n", b"40000\n", b"", b"32767\n"] {
        let expected = execute_command("run", input);
        let actual = execute_command("run-ir", input);
        assert_eq!(actual.status.code(), expected.status.code());
        assert_eq!(actual.stdout, expected.stdout);
        assert_eq!(actual.stderr, expected.stderr);
    }
}

// ====== test_cli_run_ir_reports_missing_and_extra_arguments ====== //
#[test]
fn test_cli_run_ir_reports_missing_and_extra_arguments() {
    for (arguments, expected) in [
        (vec!["run-ir"], "Manca il file sorgente. Usa --help.\n"),
        (
            vec!["run-ir", "file", "extra"],
            "Indicare un solo file sorgente. Usa --help.\n",
        ),
    ] {
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .args(arguments)
            .output()
            .unwrap();
        assert!(!output.status.success());
        assert_eq!(output.stderr, expected.as_bytes());
    }
}
