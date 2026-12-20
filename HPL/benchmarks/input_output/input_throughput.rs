use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{RuntimeLimits, StreamChannel, execute_source_with_io};
use std::hint::black_box;
use std::io::{Cursor, sink};
use std::time::Instant;

const REPETITIONS: usize = 10;
const LINE_COUNTS: &[usize] = &[100, 1000, 10000];

struct Workload {
    source: String,
    input: String,
    expected: String,
}

// ====== main ====== //
fn main() {
    println!("source_bytes,input_bytes,line_count,repetitions,run_microseconds");
    for &count in LINE_COUNTS {
        let workload = create_workload(count);
        let elapsed = measure_execution(&workload);
        println!(
            "{},{},{},{},{}",
            workload.source.len(),
            workload.input.len(),
            count,
            REPETITIONS,
            elapsed
        );
    }
}

// ====== create_workload ====== //
fn create_workload(count: usize) -> Workload {
    Workload {
        source: format!(
            r#"int main() {{ int totale = 0; for (int indice = 0; indice < {count}; indice++) {{
            string nome = getline(); if (nome == "Ada") {{ let totale = totale + 1; }}
        }} print("%d", totale); }}"#
        ),
        input: "Ada\n".repeat(count),
        expected: count.to_string(),
    }
}

// ====== measure_execution ====== //
fn measure_execution(workload: &Workload) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let mut input = Cursor::new(workload.input.as_bytes());
        let mut output = sink();
        let report = execute_source_with_io(
            black_box(&workload.source),
            ParseLimits::default(),
            RuntimeLimits::default(),
            &mut StreamChannel {
                input: &mut input,
                output: &mut output,
            },
        );
        assert!(report.diagnostics.is_empty());
        assert_eq!(report.output, workload.expected);
    }
    started.elapsed().as_micros()
}
