use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{RuntimeLimits, execute_source};
use language_compiler::semantic_analysis::analyze_source;
use std::hint::black_box;
use std::time::Instant;

const REPETITIONS: usize = 10;
const ITERATION_COUNTS: &[i64] = &[100, 1000, 10000];

// ====== main ====== //
fn main() {
    println!("source_bytes,iterations,repetitions,check_microseconds,run_microseconds");
    for &count in ITERATION_COUNTS {
        let source = format!(
            r#"int main() {{ int totale: i64 = 0;
            for (int indice = 0; indice < {count}; indice++) {{
                let totale = totale + i64(int(i64(indice)));
            }} print("%d", totale); }}"#
        );
        let expected = (i128::from(count) * i128::from(count - 1) / 2).to_string();
        println!(
            "{},{},{},{},{}",
            source.len(),
            count,
            REPETITIONS,
            measure_analysis(&source),
            measure_execution(&source, &expected)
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
