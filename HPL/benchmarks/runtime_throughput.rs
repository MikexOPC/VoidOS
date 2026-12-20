use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{RuntimeLimits, execute_source};
use language_compiler::semantic_analysis::analyze_source;
use std::hint::black_box;
use std::time::Instant;

const REPETITIONS: usize = 10;
const COUNTS: &[i64] = &[100, 1000, 10000];

// ====== main ====== //
fn main() {
    println!("source_bytes,loop_iterations,repetitions,check_microseconds,run_microseconds");
    for &count in COUNTS {
        let source = format!(
            "int main() {{ int somma: i64 = 0; for (int indice: i64 = 0; indice < {count}; indice++) {{ let somma = somma + indice; }} print(\"%d\", somma); }}"
        );
        let expected = count
            .checked_mul(count - 1)
            .and_then(|product| product.checked_div(2))
            .expect("carico rappresentabile")
            .to_string();
        let check_time = measure_analysis(&source);
        let run_time = measure_execution(&source, &expected);
        println!(
            "{},{},{},{},{}",
            source.len(),
            count,
            REPETITIONS,
            check_time,
            run_time
        );
    }
}

// ====== measure_analysis ====== //
fn measure_analysis(source: &str) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        assert!(
            analyze_source(black_box(source), ParseLimits::default())
                .diagnostics
                .is_empty()
        );
    }
    started.elapsed().as_micros()
}

// ====== measure_execution ====== //
fn measure_execution(source: &str, expected: &str) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let report = execute_source(
            black_box(source),
            ParseLimits::default(),
            RuntimeLimits::default(),
        );
        assert!(report.diagnostics.is_empty());
        assert_eq!(report.output, expected);
    }
    started.elapsed().as_micros()
}
