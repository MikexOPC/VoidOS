use language_compiler::parser::{ParseLimits, parse_source};
use language_compiler::semantic_analysis::check_source;
use std::hint::black_box;
use std::time::Instant;

const REPETITIONS: usize = 50;
const COUNTS: &[usize] = &[100, 1000, 10000];

// ====== main ====== //
fn main() {
    println!("source_bytes,iterations,parse_microseconds,check_microseconds");
    for &count in COUNTS {
        let source = format!(
            "int main() {{\n{} }}",
            (0..count)
                .map(|index| format!("int numero{index} = 100;\n"))
                .collect::<String>()
        );
        let started = Instant::now();
        for _ in 0..REPETITIONS {
            black_box(parse_source(black_box(&source), ParseLimits::default()));
        }
        let parse_time = started.elapsed().as_micros();
        let started = Instant::now();
        for _ in 0..REPETITIONS {
            assert!(check_source(black_box(&source), ParseLimits::default()).is_empty());
        }
        println!(
            "{},{},{},{}",
            source.len(),
            REPETITIONS,
            parse_time,
            started.elapsed().as_micros()
        );
    }
}
