use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;
use std::hint::black_box;
use std::time::Instant;

const REPETITIONS: usize = 50;
const FUNCTION_COUNTS: &[usize] = &[100, 1000, 5000];

// ====== main ====== //
fn main() {
    println!("source_bytes,functions,iterations,check_microseconds");
    for &function_count in FUNCTION_COUNTS {
        let source = (0..function_count)
            .map(|index| format!("function numero{index}(): int {{ return 1; }}\n"))
            .collect::<String>();
        let started = Instant::now();
        for _ in 0..REPETITIONS {
            assert!(check_source(black_box(&source), ParseLimits::default()).is_empty());
        }
        println!(
            "{},{},{},{}",
            source.len(),
            function_count,
            REPETITIONS,
            started.elapsed().as_micros()
        );
    }
}
