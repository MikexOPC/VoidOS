use language_compiler::runtime::{
    ExecutionReport, FlowExecutionLimits, IrExecutionLimits, RuntimeChannel, StreamChannel,
    execute_flow_source_with_io, execute_ir_source_with_io,
};
use std::hint::black_box;
use std::io::{Cursor, sink};
use std::time::Instant;

const REPETITIONS: usize = 10;
const SIZES: &[usize] = &[100, 1000, 10000];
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
    for &size in SIZES {
        cases.push(create_fill_and_sum_case(size));
        cases.push(create_copy_and_move_case(size));
    }
    cases
}

// ====== create_fill_and_sum_case ====== //
fn create_fill_and_sum_case(size: usize) -> Case {
    let source = format!(
        r#"function void riempi(&let buffer dati) {{ for (int i = 0; i < buffer_len(dati); i++) {{ buffer_set(dati, i, u8(i - i / 200 * 200)); }} }}
        function somma(&buffer dati): int {{ int totale = 0; for (int i = 0; i < buffer_len(dati); i++) {{ let totale = totale + i32(buffer_get(dati, i)); }} return totale; }}
        int main() {{ buffer dati = buffer_new({size}); riempi(&let dati); print("%d", somma(&dati)); }}"#
    );
    let expected: usize = (0..size).map(|index| index % 200).sum();
    Case {
        name: "fill_and_sum",
        size,
        source,
        expected: expected.to_string(),
    }
}

// ====== create_copy_and_move_case ====== //
fn create_copy_and_move_case(size: usize) -> Case {
    let source = format!(
        r#"function passa(buffer dati): buffer {{ return dati; }}
        int main() {{ int totale = 0; for (int i = 0; i < {size}; i++) {{ buffer a = buffer_new(16); buffer b = buffer_copy(&a); buffer c = passa(b); let totale = totale + buffer_len(&c); }} print("%d", totale); }}"#
    );
    Case {
        name: "copy_and_move",
        size,
        source,
        expected: (size * 16).to_string(),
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
