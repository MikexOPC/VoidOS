use language_compiler::code_generator::{
    OptimizationLevel, compile_llvm_to_executable, emit_llvm_source,
};
use language_compiler::intermediate_representation::LoweringLimits;
use language_compiler::intermediate_representation::control_flow::ControlFlowLimits;
use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{IrExecutionLimits, RuntimeLimits, execute_ir_source};
use std::fs;
use std::process::Command;
use std::time::Instant;

const REPETITIONS: usize = 5;

struct Case {
    name: &'static str,
    source: String,
    expected_output: &'static str,
}

// ====== main ====== //
fn main() {
    println!(
        "case,repetitions,ir_microseconds,native_compile_microseconds,native_run_microseconds"
    );
    for case in create_cases() {
        let ir_us = measure_ir(&case);
        let (compile_us, run_us) = measure_native(&case);
        println!("{},{REPETITIONS},{ir_us},{compile_us},{run_us}", case.name);
    }
}

// ====== create_cases ====== //
fn create_cases() -> Vec<Case> {
    vec![
        Case {
            name: "fib_20",
            source: r#"
function fib(int n): int {
    if (n <= 1) { return n; }
    return fib(n - 1) + fib(n - 2);
}
int main() {
    print("%d", fib(20));
    return 0;
}
"#
            .to_owned(),
            expected_output: "6765",
        },
        Case {
            name: "array_1024_x50",
            source: r#"
function void riempi(&let int dati[1024]) {
    for (int i = 0; i < 1024; i++) {
        let dati[i] = i - i / 100 * 100;
    }
}
function somma(&int dati[1024]): int {
    int totale = 0;
    for (int i = 0; i < 1024; i++) {
        let totale = totale + dati[i];
    }
    return totale;
}
int main() {
    int dati[1024] = [0; 1024];
    int acc = 0;
    for (int r = 0; r < 50; r++) {
        riempi(&let dati);
        let acc = acc + somma(&dati);
    }
    print("%d", acc);
    return 0;
}
"#
            .to_owned(),
            expected_output: "2488800",
        },
    ]
}

// ====== measure_ir ====== //
fn measure_ir(case: &Case) -> u128 {
    let limits = IrExecutionLimits {
        runtime: RuntimeLimits {
            maximum_steps: 50_000_000,
            ..RuntimeLimits::default()
        },
        ..IrExecutionLimits::default()
    };
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let report = execute_ir_source(&case.source, limits);
        assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
        assert_eq!(report.output, case.expected_output);
    }
    started.elapsed().as_micros()
}

// ====== measure_native ====== //
fn measure_native(case: &Case) -> (u128, u128) {
    let suffix = if cfg!(windows) { ".exe" } else { "" };
    let exe_path = std::env::temp_dir().join(format!("hpl_bench_{}{suffix}", case.name));
    let compile_start = Instant::now();
    let llvm_ir = emit_llvm_source(
        &case.source,
        ParseLimits::default(),
        LoweringLimits::default(),
        ControlFlowLimits::default(),
    )
    .expect("LLVM IR generato");
    compile_llvm_to_executable(&llvm_ir, &exe_path, OptimizationLevel::Speed)
        .expect("compilazione nativa riuscita");
    let compile_us = compile_start.elapsed().as_micros();

    let run_start = Instant::now();
    for _ in 0..REPETITIONS {
        let output = Command::new(&exe_path)
            .output()
            .expect("eseguibile avviabile");
        assert!(output.status.success());
        assert_eq!(
            String::from_utf8_lossy(&output.stdout).replace("\r\n", "\n"),
            case.expected_output
        );
    }
    let run_us = run_start.elapsed().as_micros();
    let _ = fs::remove_file(&exe_path);
    (compile_us, run_us)
}
