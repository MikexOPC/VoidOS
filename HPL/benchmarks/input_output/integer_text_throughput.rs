use language_compiler::integer_kind::IntegerKind;
use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{RuntimeLimits, StreamChannel, execute_source_with_io};
use language_compiler::standard_library::parse_integer_text;
use std::hint::black_box;
use std::io::{Cursor, sink};
use std::time::Instant;

const REPETITIONS: usize = 10;
const COUNTS: &[usize] = &[100, 1000, 10000];

// ====== main ====== //
fn main() {
    println!("count,repetitions,text_bytes,parse_microseconds,run_microseconds");
    for &count in COUNTS {
        let text = format!("{}42", "0".repeat(count));
        let elapsed = measure_parser(&text);
        let runtime = measure_execution(count);
        println!("{count},{REPETITIONS},{},{elapsed},{runtime}", text.len());
    }
}

// ====== measure_parser ====== //
fn measure_parser(text: &str) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        assert_eq!(
            parse_integer_text(black_box(text), IntegerKind::I64),
            Ok(42)
        );
    }
    started.elapsed().as_micros()
}

// ====== measure_execution ====== //
fn measure_execution(count: usize) -> u128 {
    let source = format!(
        r#"int main() {{ int totale: i64 = 0;
        for (int indice = 0; indice < {count}; indice++) {{ let totale = totale + parse_i64(getline()); }}
        print("%d", totale); }}"#
    );
    let input = "42\n".repeat(count);
    let expected = (count * 42).to_string();
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let report = execute_source_with_io(
            black_box(&source),
            ParseLimits::default(),
            RuntimeLimits::default(),
            &mut StreamChannel {
                input: &mut Cursor::new(input.as_bytes()),
                output: &mut sink(),
            },
        );
        assert!(report.diagnostics.is_empty());
        assert_eq!(report.output, expected);
    }
    started.elapsed().as_micros()
}
