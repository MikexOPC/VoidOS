use std::path::Path;
use std::process::{Command, Output};

const ENGINE_COMMANDS: [&str; 2] = ["run", "run-ir"];

// ====== run_hplc ====== //
fn run_hplc(command: &str, options: &[&str], fixture: Option<&str>) -> Output {
    let mut process = Command::new(env!("CARGO_BIN_EXE_hplc"));
    process.arg(command).args(options);
    if let Some(fixture) = fixture {
        process.arg(
            Path::new(env!("CARGO_MANIFEST_DIR"))
                .join("tests/end_to_end/exit_codes")
                .join(fixture),
        );
    }
    process.output().expect("CLI avviabile")
}

// ====== assert_exit_code ====== //
fn assert_exit_code(output: &Output, expected: i32) {
    assert_eq!(output.status.code(), Some(expected));
}

// ====== test_run_commands_use_main_result_as_exit_code ====== //
#[test]
fn test_run_commands_use_main_result_as_exit_code() {
    for command in ENGINE_COMMANDS {
        let output = run_hplc(command, &[], Some("exit_code_three.hpl"));
        assert_exit_code(&output, 3);
        assert!(output.stdout.is_empty());
        assert!(output.stderr.is_empty());
    }
}

// ====== test_run_commands_reject_main_result_outside_exit_code_range ====== //
#[test]
fn test_run_commands_reject_main_result_outside_exit_code_range() {
    for command in ENGINE_COMMANDS {
        for fixture in ["exit_code_256.hpl", "exit_code_negative.hpl"] {
            let output = run_hplc(command, &[], Some(fixture));
            assert_exit_code(&output, 1);
            assert!(String::from_utf8_lossy(&output.stderr).contains("errore[E0409]"));
        }
    }
}

// ====== test_run_commands_apply_default_step_limit ====== //
#[test]
fn test_run_commands_apply_default_step_limit() {
    for command in ENGINE_COMMANDS {
        let output = run_hplc(command, &[], Some("long_loop.hpl"));
        assert_exit_code(&output, 1);
        assert!(String::from_utf8_lossy(&output.stderr).contains("errore[E0405]"));
    }
}

// ====== test_run_commands_accept_raised_step_limit ====== //
#[test]
fn test_run_commands_accept_raised_step_limit() {
    for command in ENGINE_COMMANDS {
        let output = run_hplc(
            command,
            &["--max-steps", "100000000"],
            Some("long_loop.hpl"),
        );
        assert_exit_code(&output, 0);
        assert_eq!(String::from_utf8_lossy(&output.stdout), "19999900000\n");
    }
}

// ====== test_run_commands_apply_default_call_limit ====== //
#[test]
fn test_run_commands_apply_default_call_limit() {
    for command in ENGINE_COMMANDS {
        let output = run_hplc(command, &[], Some("deep_recursion.hpl"));
        assert_exit_code(&output, 1);
        assert!(String::from_utf8_lossy(&output.stderr).contains("errore[E0406]"));
    }
}

// ====== test_run_commands_accept_raised_call_limit ====== //
#[test]
fn test_run_commands_accept_raised_call_limit() {
    for command in ENGINE_COMMANDS {
        let output = run_hplc(command, &["--max-calls", "300"], Some("deep_recursion.hpl"));
        assert_exit_code(&output, 0);
        assert_eq!(String::from_utf8_lossy(&output.stdout), "0\n");
    }
}

// ====== test_run_commands_report_invalid_options ====== //
#[test]
fn test_run_commands_report_invalid_options() {
    let cases: [(&[&str], Option<&str>, &str); 5] = [
        (
            &["--max-steps"],
            None,
            "L'opzione --max-steps richiede un numero intero non negativo.\n",
        ),
        (
            &["--max-calls", "abc"],
            Some("exit_code_three.hpl"),
            "Il valore 'abc' di --max-calls non è un numero intero non negativo valido.\n",
        ),
        (
            &["--sconosciuta"],
            Some("exit_code_three.hpl"),
            "Opzione sconosciuta: --sconosciuta. Usa --help.\n",
        ),
        (
            &["altro.hpl"],
            Some("exit_code_three.hpl"),
            "Indicare un solo file sorgente. Usa --help.\n",
        ),
        (&[], None, "Manca il file sorgente. Usa --help.\n"),
    ];
    for command in ENGINE_COMMANDS {
        for (options, fixture, expected) in cases {
            let output = run_hplc(command, options, fixture);
            assert_exit_code(&output, 1);
            assert!(output.stdout.is_empty());
            assert_eq!(String::from_utf8_lossy(&output.stderr), expected);
        }
    }
}
