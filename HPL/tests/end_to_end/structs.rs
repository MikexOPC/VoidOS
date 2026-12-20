use std::path::{Path, PathBuf};
use std::process::{Command, Output};

// ====== example_path ====== //
fn example_path(name: &str) -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/structs")
        .join(name)
}

// ====== run_command ====== //
fn run_command(command: &str, name: &str) -> Output {
    Command::new(env!("CARGO_BIN_EXE_hplc"))
        .arg(command)
        .arg(example_path(name))
        .output()
        .expect("CLI avviabile")
}

// ====== test_check_command_accepts_the_struct_example ====== //
#[test]
fn test_check_command_accepts_the_struct_example() {
    let output = run_command("check", "struct_basics.hpl");
    assert!(output.status.success(), "{:?}", output);
    assert_eq!(
        String::from_utf8_lossy(&output.stdout),
        "Controlli iniziali superati (controllo dei tipi parziale).\n"
    );
}

// ====== test_check_command_reports_use_after_moving_a_struct ====== //
#[test]
fn test_check_command_reports_use_after_moving_a_struct() {
    let output = run_command("check", "use_after_move.hpl");
    assert!(!output.status.success());
    let stderr = String::from_utf8_lossy(&output.stderr);
    assert!(
        stderr.contains("use_after_move.hpl:11:30: errore[E1001]"),
        "{stderr}"
    );
    assert!(stderr.contains("buffer_len(&c.dati));"));
}

// ====== test_run_command_rejects_structs_while_run_ir_executes_them ====== //
#[test]
fn test_run_command_rejects_structs_while_run_ir_executes_them() {
    let rejected = run_command("run", "struct_basics.hpl");
    assert!(!rejected.status.success());
    assert!(String::from_utf8_lossy(&rejected.stderr).contains("errore[E0402]"));
    let executed = run_command("run-ir", "struct_basics.hpl");
    assert_eq!(executed.status.code(), Some(11));
    assert!(executed.stderr.is_empty());
}
