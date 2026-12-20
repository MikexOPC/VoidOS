use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{
    ExecutionReport, FlowExecutionLimits, IrExecutionLimits, RuntimeChannel, RuntimeLimits,
    StreamChannel, execute_flow_source_with_io, execute_ir_source_with_io, execute_source_with_io,
};
use std::hint::black_box;
use std::io::{Cursor, sink};
use std::time::Instant;

const REPETITIONS: usize = 10;
const COUNTS: &[usize] = &[100, 1000, 10000];
const FIBONACCI_ARGUMENTS: &[usize] = &[10, 15];
type Executor = fn(&str, &mut dyn RuntimeChannel) -> ExecutionReport;

struct Case {
    name: &'static str,
    size: usize,
    source: String,
    input: Vec<u8>,
    expected: String,
}

// ====== main ====== //
fn main() {
    println!("case,size,repetitions,ast_microseconds,ir_microseconds,flow_microseconds");
    for case in create_cases() {
        let ast = measure_execution(execute_ast, &case);
        let ir = measure_execution(execute_ir, &case);
        let flow = measure_execution(execute_flow, &case);
        println!(
            "{},{},{REPETITIONS},{ast},{ir},{flow}",
            case.name, case.size
        );
    }
}

// ====== create_cases ====== //
fn create_cases() -> Vec<Case> {
    let mut cases = Vec::new();
    for &count in COUNTS {
        cases.push(create_cpu_case(count));
        cases.push(create_logic_case(count));
        cases.push(create_input_case(count));
    }
    for &argument in FIBONACCI_ARGUMENTS {
        cases.push(create_recursion_case(argument));
    }
    cases
}

// ====== create_cpu_case ====== //
fn create_cpu_case(count: usize) -> Case {
    let source = format!(
        r#"function somma(int totale: i64, int numero: i64): i64 {{ return totale + numero; }}
        int main() {{ int totale: i64 = 0; for (int indice = 0; indice < {count}; indice++) {{ let totale = somma(totale, i64(indice)); }}
        print("%d", totale); }}"#
    );
    Case {
        name: "cpu",
        size: count,
        source,
        input: Vec::new(),
        expected: (count * (count - 1) / 2).to_string(),
    }
}

// ====== create_logic_case ====== //
fn create_logic_case(count: usize) -> Case {
    let source = format!(
        r#"int main() {{ int pari: i64 = 0; int indice: i64 = 0;
        while (indice < {count} && pari >= 0) {{ if (indice / 2 * 2 == indice || false) {{ let pari = pari + 1; }} let indice = indice + 1; }}
        print("%d", pari); }}"#
    );
    Case {
        name: "logic",
        size: count,
        source,
        input: Vec::new(),
        expected: count.div_ceil(2).to_string(),
    }
}

// ====== create_input_case ====== //
fn create_input_case(count: usize) -> Case {
    let source = format!(
        r#"int main() {{ int totale: i64 = 0; int numero: i64 = 0;
        for (int indice = 0; indice < {count}; indice++) {{ getline(&let numero); let totale = totale + numero; }}
        print("%d", totale); }}"#
    );
    Case {
        name: "input",
        size: count,
        source,
        input: "42\n".repeat(count).into_bytes(),
        expected: (count * 42).to_string(),
    }
}

// ====== create_recursion_case ====== //
fn create_recursion_case(argument: usize) -> Case {
    let source = format!(
        r#"function fib(int n): int {{ if (n < 2) {{ return n; }} return fib(n - 1) + fib(n - 2); }}
        int main() {{ print("%d", fib({argument})); }}"#
    );
    let (mut previous, mut current) = (0usize, 1usize);
    for _ in 0..argument {
        (previous, current) = (current, previous + current);
    }
    Case {
        name: "recursion",
        size: argument,
        source,
        input: Vec::new(),
        expected: previous.to_string(),
    }
}

// ====== measure_execution ====== //
fn measure_execution(executor: Executor, case: &Case) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let report = executor(
            black_box(&case.source),
            &mut StreamChannel {
                input: &mut Cursor::new(case.input.as_slice()),
                output: &mut sink(),
            },
        );
        assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
        assert_eq!(report.output, case.expected);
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

// ====== execute_flow ====== //
fn execute_flow(source: &str, channel: &mut dyn RuntimeChannel) -> ExecutionReport {
    execute_flow_source_with_io(source, FlowExecutionLimits::default(), channel)
}
