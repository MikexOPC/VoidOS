use std::path::{Path, PathBuf};
use std::process::{Command, Output};

// ====== example_path ====== //
fn example_path(name: &str) -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("examples/ownership")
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

// ====== test_check_command_accepts_the_buffer_example ====== //
#[test]
fn test_check_command_accepts_the_buffer_example() {
    let output = run_command("check", "buffer_basics.hpl");
    assert!(output.status.success(), "{:?}", output);
    assert_eq!(
        String::from_utf8_lossy(&output.stdout),
        "Controlli iniziali superati (controllo dei tipi parziale).\n"
    );
}

// ====== test_check_command_reports_use_after_move_with_position ====== //
#[test]
fn test_check_command_reports_use_after_move_with_position() {
    let output = run_command("check", "use_after_move.hpl");
    assert!(!output.status.success());
    assert!(output.stdout.is_empty());
    let stderr = String::from_utf8_lossy(&output.stderr);
    assert!(
        stderr.contains("use_after_move.hpl:7:30: errore[E1001]"),
        "{stderr}"
    );
    assert!(stderr.contains("Il valore è stato spostato e non è più disponibile."));
    assert!(stderr.contains("    print(\"%d\\n\", buffer_len(&dati));"));
}

// ====== test_run_command_rejects_buffers_while_run_ir_executes_them ====== //
#[test]
fn test_run_command_rejects_buffers_while_run_ir_executes_them() {
    let rejected = run_command("run", "buffer_basics.hpl");
    assert!(!rejected.status.success());
    assert!(rejected.stdout.is_empty());
    assert!(String::from_utf8_lossy(&rejected.stderr).contains("E0402"));
    let executed = run_command("run-ir", "buffer_basics.hpl");
    assert!(executed.status.success(), "{:?}", executed);
    assert_eq!(
        String::from_utf8_lossy(&executed.stdout),
        "28
28 28
"
    );
}

// ====== test_ir_command_dumps_buffer_programs ====== //
#[test]
fn test_ir_command_dumps_buffer_programs() {
    let output = run_command("ir", "buffer_basics.hpl");
    assert!(output.status.success(), "{:?}", output);
    let dump = String::from_utf8_lossy(&output.stdout);
    assert!(dump.contains("Buffer"));
    assert!(dump.contains("SharedBorrow"));
    assert!(dump.contains("ExclusiveBorrow"));
    assert!(dump.contains("BufferNew"));
}
