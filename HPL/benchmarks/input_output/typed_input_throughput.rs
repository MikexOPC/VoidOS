use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{RuntimeLimits, StreamChannel, execute_source_with_io};
use std::hint::black_box;
use std::io::{Cursor, sink};
use std::time::Instant;

const REPETITIONS: usize = 10;
const COUNTS: &[usize] = &[100, 1000, 10000];

// ====== main ====== //
fn main() {
    println!("count,repetitions,typed_microseconds,value_microseconds");
    for &count in COUNTS {
        let typed_source = format!(
            r#"int main() {{ int totale: i64 = 0; int numero: i64 = 0;
            for (int indice = 0; indice < {count}; indice++) {{ getline(&let numero); let totale = totale + numero; }}
            print("%d", totale); }}"#
        );
        let value_source = format!(
            r#"int main() {{ int totale: i64 = 0; int numero: i64 = 0;
            for (int indice = 0; indice < {count}; indice++) {{ let numero = parse_i64(getline()); let totale = totale + numero; }}
            print("%d", totale); }}"#
        );
        let typed = measure_execution(&typed_source, count);
        let value = measure_execution(&value_source, count);
        println!("{count},{REPETITIONS},{typed},{value}");
    }
}

// ====== measure_execution ====== //
fn measure_execution(source: &str, count: usize) -> u128 {
    let input = "42\n".repeat(count);
    let expected = (count * 42).to_string();
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let report = execute_source_with_io(
            black_box(source),
            ParseLimits::default(),
            RuntimeLimits::default(),
            &mut StreamChannel {
                input: &mut Cursor::new(input.as_bytes()),
                output: &mut sink(),
            },
        );
        assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
        assert_eq!(report.output, expected);
    }
    started.elapsed().as_micros()
}
