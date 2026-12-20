use language_compiler::parser::{ParseLimits, parse_source};
use std::hint::black_box;
use std::time::Instant;

const REPETITIONS: usize = 50;
const DECLARATION_COUNTS: &[usize] = &[100, 1000, 10000];

// ====== main ====== //
fn main() {
    println!("source_bytes,iterations,total_microseconds,statements_per_iteration");
    for &declaration_count in DECLARATION_COUNTS {
        let source = format!(
            "int main() {{\n{} }}",
            "int numero = 100;\n".repeat(declaration_count)
        );
        let started = Instant::now();
        let mut statement_count = 0;
        for _ in 0..REPETITIONS {
            let report = parse_source(black_box(&source), ParseLimits::default());
            assert!(report.diagnostics.is_empty());
            statement_count = black_box(report.program.statements.len());
        }
        println!(
            "{},{},{},{}",
            source.len(),
            REPETITIONS,
            started.elapsed().as_micros(),
            statement_count
        );
    }
}
