use crate::parser::ParseLimits;
use crate::runtime::{
    RuntimeLimits, StreamChannel, preflight::prepare_execution, state::Machine, value::Value,
};
use crate::semantic_analysis::analyze_source;
use std::io::Cursor;
mod channel_tests;

// ====== observe_failed_input ====== //
fn observe_failed_input(
    source: &str,
    input: &[u8],
    limits: RuntimeLimits,
) -> (Value, &'static str, usize) {
    let analysis = analyze_source(source, ParseLimits::default());
    assert!(
        analysis.diagnostics.is_empty(),
        "{:?}",
        analysis.diagnostics
    );
    let prepared = prepare_execution(&analysis).expect("programma supportato");
    let mut channel = StreamChannel {
        input: &mut Cursor::new(input),
        output: &mut Vec::new(),
    };
    let mut machine = Machine::create_machine(&analysis, &prepared, limits, &mut channel);
    let error = machine.run_program().expect_err("errore di input previsto");
    let value = machine
        .read_binding("numero")
        .expect("variabile conservata")
        .value;
    (
        value,
        error.kind.describe_error().0,
        machine
            .text_budget
            .remaining_bytes(limits.maximum_text_bytes),
    )
}

// ====== test_failed_numeric_input_preserves_previous_value ====== //
#[test]
fn test_failed_numeric_input_preserves_previous_value() {
    let source = "int numero: i16 = 7; int main() { getline(&let numero); }";
    for (input, code) in [
        (b"abc\n".as_slice(), "E0601"),
        (b"40000\n", "E0602"),
        (b"", "E0501"),
    ] {
        let (value, actual, remaining) =
            observe_failed_input(source, input, RuntimeLimits::default());
        assert_eq!(value, Value::Integer(7));
        assert_eq!(actual, code);
        assert_eq!(remaining, RuntimeLimits::default().maximum_text_bytes);
    }
}

// ====== test_failed_text_quota_preserves_previous_string ====== //
#[test]
fn test_failed_text_quota_preserves_previous_string() {
    let source = "string numero = \"abcd\"; int main() { getline(&let numero); }";
    let limits = RuntimeLimits {
        maximum_text_bytes: 7,
        ..RuntimeLimits::default()
    };
    let (value, code, remaining) = observe_failed_input(source, b"wxyz\n", limits);
    let Value::Text(storage) = value else {
        panic!("stringa prevista");
    };
    assert_eq!(storage.text, "abcd");
    assert_eq!(code, "E0407");
    assert_eq!(remaining, 3);
}

// ====== test_failed_input_value_limit_preserves_binding_before_reading ====== //
#[test]
fn test_failed_input_value_limit_preserves_binding_before_reading() {
    let source = "int numero: i16 = 7; int main() { getline(&let numero); }";
    let analysis = analyze_source(source, ParseLimits::default());
    let prepared = prepare_execution(&analysis).unwrap();
    let mut reader = Cursor::new(b"12\n34\n");
    let mut channel = StreamChannel {
        input: &mut reader,
        output: &mut Vec::new(),
    };
    let mut machine =
        Machine::create_machine(&analysis, &prepared, RuntimeLimits::default(), &mut channel);
    machine.run_program().unwrap();
    machine.limits.maximum_values = 0;
    assert!(machine.execute_getline_into("numero").is_err());
    assert_eq!(
        machine.read_binding("numero").unwrap().value,
        Value::Integer(12)
    );
    drop(machine);
    assert_eq!(reader.position(), 3);
}
