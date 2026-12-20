use crate::intermediate_representation::{ExpressionKind, LoweringLimits, lower_source};
use crate::parser::ParseLimits;
use crate::runtime::ir_execution::{preflight::prepare_execution, state::Machine};
use crate::runtime::{RuntimeLimits, StreamChannel, value::Value};
use std::io::Cursor;

// ====== observe_failed_input ====== //
fn observe_failed_input(
    source: &str,
    input: &[u8],
    limits: RuntimeLimits,
) -> (Value, &'static str, usize) {
    let program = lower_source(source, ParseLimits::default(), LoweringLimits::default())
        .program
        .unwrap();
    let prepared = prepare_execution(&program).unwrap();
    let mut channel = StreamChannel {
        input: &mut Cursor::new(input),
        output: &mut Vec::new(),
    };
    let mut machine = Machine::create_machine(&program, &prepared, limits, &mut channel);
    let error = machine.run_program().unwrap_err();
    let value = machine.read_binding(0).unwrap();
    (
        value,
        error.kind.describe_error().0,
        machine
            .text_budget
            .remaining_bytes(limits.maximum_text_bytes),
    )
}

// ====== test_ir_failed_numeric_input_preserves_previous_binding ====== //
#[test]
fn test_ir_failed_numeric_input_preserves_previous_binding() {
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

// ====== test_ir_failed_text_quota_preserves_previous_string ====== //
#[test]
fn test_ir_failed_text_quota_preserves_previous_string() {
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

// ====== test_ir_value_limit_prevents_input_and_binding_modification ====== //
#[test]
fn test_ir_value_limit_prevents_input_and_binding_modification() {
    let source = "int numero: i16 = 7; int main() { getline(&let numero); }";
    let program = lower_source(source, ParseLimits::default(), LoweringLimits::default())
        .program
        .unwrap();
    let prepared = prepare_execution(&program).unwrap();
    let destination = program
        .expressions
        .iter()
        .position(|expression| matches!(expression.kind, ExpressionKind::InputDestination(_)))
        .unwrap();
    let mut reader = Cursor::new(b"12\n34\n");
    let mut channel = StreamChannel {
        input: &mut reader,
        output: &mut Vec::new(),
    };
    let mut machine =
        Machine::create_machine(&program, &prepared, RuntimeLimits::default(), &mut channel);
    machine.run_program().unwrap();
    machine.limits.maximum_values = 0;
    assert!(machine.execute_input_destination(&[destination]).is_err());
    assert_eq!(machine.read_binding(0).unwrap(), Value::Integer(12));
    drop(machine);
    assert_eq!(reader.position(), 3);
}
