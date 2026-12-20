use language_compiler::lexer::lex_source;
use language_compiler::source_reader::SourceLimits;
use std::hint::black_box;
use std::time::Instant;

const REPETITIONS: usize = 50;

// ====== main ====== //
fn main() {
    println!("source_bytes,iterations,total_microseconds,tokens_per_iteration");
    for declaration_count in [100, 1000, 10000] {
        let source = "int numero = 100;\n".repeat(declaration_count);
        let started = Instant::now();
        let mut token_count = 0;
        for _ in 0..REPETITIONS {
            let report = lex_source(black_box(&source), SourceLimits::default());
            assert!(report.diagnostics.is_empty());
            token_count = black_box(report.tokens.len());
        }
        println!(
            "{},{},{},{}",
            source.len(),
            REPETITIONS,
            started.elapsed().as_micros(),
            token_count
        );
    }
}
