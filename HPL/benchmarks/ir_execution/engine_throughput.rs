use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{
    ExecutionReport, IrExecutionLimits, RuntimeChannel, RuntimeLimits, StreamChannel,
    execute_ir_source_with_io, execute_source_with_io,
};
use std::hint::black_box;
use std::io::{Cursor, sink};
use std::time::Instant;

const REPETITIONS: usize = 10;
const COUNTS: &[usize] = &[100, 1000, 10000];
type Executor = fn(&str, &mut dyn RuntimeChannel) -> ExecutionReport;

// ====== main ====== //
fn main() {
    println!("case,count,repetitions,ast_microseconds,ir_microseconds");
    for &count in COUNTS {
        measure_cpu(count);
        measure_input(count);
    }
}

// ====== measure_cpu ====== //
fn measure_cpu(count: usize) {
    let source = format!(
        r#"function somma(int totale: i64, int numero: i64): i64 {{ return totale + numero; }}
        int main() {{ int totale: i64 = 0; for (int indice = 0; indice < {count}; indice++) {{ let totale = somma(totale, i64(indice)); }}
        print("%d", totale); }}"#
    );
    let expected = (count * (count - 1) / 2).to_string();
    let ast = measure_execution(execute_ast, &source, b"", &expected);
    let ir = measure_execution(execute_ir, &source, b"", &expected);
    println!("cpu,{count},{REPETITIONS},{ast},{ir}");
}

// ====== measure_input ====== //
fn measure_input(count: usize) {
    let source = format!(
        r#"int main() {{ int totale: i64 = 0; int numero: i64 = 0;
        for (int indice = 0; indice < {count}; indice++) {{ getline(&let numero); let totale = totale + numero; }}
        print("%d", totale); }}"#
    );
    let input = "42\n".repeat(count);
    let expected = (count * 42).to_string();
    let ast = measure_execution(execute_ast, &source, input.as_bytes(), &expected);
    let ir = measure_execution(execute_ir, &source, input.as_bytes(), &expected);
    println!("input,{count},{REPETITIONS},{ast},{ir}");
}

// ====== measure_execution ====== //
fn measure_execution(executor: Executor, source: &str, input: &[u8], expected: &str) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let report = executor(
            black_box(source),
            &mut StreamChannel {
                input: &mut Cursor::new(input),
                output: &mut sink(),
            },
        );
        assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
        assert_eq!(report.output, expected);
    }
    started.elapsed().as_micros()
}

// ====== execute_ast ====== //
fn execute_ast(source: &str, channel: &mut dyn RuntimeChannel) -> ExecutionReport {
    execute_source_with_io(
        source,
        ParseLimits::default(),
        RuntimeLimits::default(),
        channel,
    )
}

// ====== execute_ir ====== //
fn execute_ir(source: &str, channel: &mut dyn RuntimeChannel) -> ExecutionReport {
    execute_ir_source_with_io(source, IrExecutionLimits::default(), channel)
}
