use language_compiler::runtime::{
    ExecutionReport, FlowExecutionLimits, IrExecutionLimits, RuntimeChannel, StreamChannel,
    execute_flow_source_with_io, execute_ir_source_with_io,
};
use std::hint::black_box;
use std::io::{Cursor, sink};
use std::time::Instant;

const REPETITIONS: usize = 10;
const ARRAY_SIZES: &[usize] = &[64, 256, 1024];
const COPY_ITERATIONS: &[usize] = &[100, 500, 1000];
type Executor = fn(&str, &mut dyn RuntimeChannel) -> ExecutionReport;

struct Case {
    name: &'static str,
    size: usize,
    source: String,
    expected: String,
}

// ====== main ====== //
fn main() {
    println!("case,size,repetitions,ir_microseconds,flow_microseconds");
    for case in create_cases() {
        let ir = measure_execution(execute_ir, &case);
        let flow = measure_execution(execute_flow, &case);
        println!("{},{},{REPETITIONS},{ir},{flow}", case.name, case.size);
    }
}

// ====== create_cases ====== //
fn create_cases() -> Vec<Case> {
    let mut cases = Vec::new();
    for &size in ARRAY_SIZES {
        cases.push(create_fill_and_sum_case(size));
    }
    for &iterations in COPY_ITERATIONS {
        cases.push(create_copy_and_pass_case(iterations));
    }
    cases
}

// ====== create_fill_and_sum_case ====== //
fn create_fill_and_sum_case(size: usize) -> Case {
    let source = format!(
        r#"function void riempi(&let int dati[{size}]) {{ for (int i = 0; i < {size}; i++) {{ let dati[i] = i - i / 200 * 200; }} }}
        function somma(&int dati[{size}]): int {{ int totale = 0; for (int i = 0; i < {size}; i++) {{ let totale = totale + dati[i]; }} return totale; }}
        int main() {{ int dati[{size}] = [0; {size}]; riempi(&let dati); print("%d", somma(&dati)); return 0; }}"#
    );
    let expected: usize = (0..size).map(|index| index % 200).sum();
    Case {
        name: "fill_and_sum",
        size,
        source,
        expected: expected.to_string(),
    }
}

// ====== create_copy_and_pass_case ====== //
fn create_copy_and_pass_case(iterations: usize) -> Case {
    let source = format!(
        r#"function passa(int dati[16]): int[16] {{ return dati; }}
        int main() {{ int totale = 0; for (int i = 0; i < {iterations}; i++) {{ int a[16] = [1; 16]; int b[16] = passa(a); let totale = totale + b[0] + b[15]; }} print("%d", totale); return 0; }}"#
    );
    Case {
        name: "copy_and_pass",
        size: iterations,
        source,
        expected: (iterations * 2).to_string(),
    }
}

// ====== measure_execution ====== //
fn measure_execution(executor: Executor, case: &Case) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let report = executor(
            black_box(&case.source),
            &mut StreamChannel {
                input: &mut Cursor::new(Vec::<u8>::new()),
                output: &mut sink(),
            },
        );
        assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
        assert_eq!(report.output, case.expected);
    }
    started.elapsed().as_micros()
}

// ====== execute_ir ====== //
fn execute_ir(source: &str, channel: &mut dyn RuntimeChannel) -> ExecutionReport {
    execute_ir_source_with_io(source, IrExecutionLimits::default(), channel)
}

// ====== execute_flow ====== //
fn execute_flow(source: &str, channel: &mut dyn RuntimeChannel) -> ExecutionReport {
    execute_flow_source_with_io(source, FlowExecutionLimits::default(), channel)
}
