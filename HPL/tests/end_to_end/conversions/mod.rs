use std::process::Command;

// ====== test_run_command_executes_integer_conversion_example ====== //
#[test]
fn test_run_command_executes_integer_conversion_example() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/runtime/conversions/integer_conversions.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("run")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(output.status.success(), "{:?}", output.stderr);
    assert!(output.stderr.is_empty());
    assert_eq!(
        output.stdout,
        include_bytes!("../../../examples/runtime/conversions/integer_conversions.stdout")
    );
}

// ====== test_check_command_does_not_execute_narrowing_conversion ====== //
#[test]
fn test_check_command_does_not_execute_narrowing_conversion() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/conversions/out_of_range.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("check")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(output.status.success());
    assert!(output.stderr.is_empty());
    assert!(!String::from_utf8_lossy(&output.stdout).contains("prima"));
}

// ====== test_run_command_reports_conversion_overflow_at_call ====== //
#[test]
fn test_run_command_reports_conversion_overflow_at_call() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("tests/end_to_end/conversions/out_of_range.hpl");
    let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg("run")
        .arg(path)
        .output()
        .expect("CLI avviabile");
    assert!(!output.status.success());
    assert_eq!(output.stdout, b"prima\n");
    let diagnostic = String::from_utf8_lossy(&output.stderr);
    assert!(diagnostic.contains("errore[E0403]"));
    assert!(diagnostic.contains(":4:24"));
    assert!(diagnostic.contains("i16(grande)"));
}

// ====== test_run_commands_execute_integer_kinds_example ====== //
#[test]
fn test_run_commands_execute_integer_kinds_example() {
    let path = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/runtime/integer_kinds/integer_kinds.hpl");
    for command in ["run", "run-ir"] {
        let output = Command::new(env!("CARGO_BIN_EXE_hplc"))
            .arg(command)
            .arg(&path)
            .output()
            .expect("CLI avviabile");
        assert!(output.status.success(), "{:?}", output.stderr);
        assert!(output.stderr.is_empty());
        assert_eq!(
            output.stdout,
            include_bytes!("../../../examples/runtime/integer_kinds/integer_kinds.stdout")
        );
    }
}
