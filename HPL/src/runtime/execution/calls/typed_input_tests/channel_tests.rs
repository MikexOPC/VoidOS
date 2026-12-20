use super::*;
use crate::diagnostics::{ErrorKind, InputError};
use crate::runtime::{InputLimits, RuntimeChannel};

struct FailingChannel {
    output: String,
}

impl RuntimeChannel for FailingChannel {
    // ====== read_line ====== //
    fn read_line(&mut self, _: InputLimits) -> Result<String, ErrorKind> {
        assert_eq!(self.output, "Numero? ");
        Err(ErrorKind::Input(InputError::ReadFailure))
    }

    // ====== write_output ====== //
    fn write_output(&mut self, text: &str) -> Result<(), ErrorKind> {
        self.output.push_str(text);
        Ok(())
    }
}

// ====== test_failed_channel_keeps_value_and_receives_prompt_before_read ====== //
#[test]
fn test_failed_channel_keeps_value_and_receives_prompt_before_read() {
    let source = "int numero: i16 = 7; int main() { print(\"Numero? \"); getline(&let numero); }";
    let analysis = analyze_source(source, ParseLimits::default());
    let prepared = prepare_execution(&analysis).unwrap();
    let mut channel = FailingChannel {
        output: String::new(),
    };
    let mut machine =
        Machine::create_machine(&analysis, &prepared, RuntimeLimits::default(), &mut channel);
    let error = machine.run_program().unwrap_err();
    assert_eq!(error.kind.describe_error().0, "E0503");
    assert_eq!(
        machine.read_binding("numero").unwrap().value,
        Value::Integer(7)
    );
}

// ====== test_uninitialized_global_destination_is_rejected_before_input ====== //
#[test]
fn test_uninitialized_global_destination_is_rejected_before_input() {
    let source = "int primo = leggi(); int numero: i16 = 7; function leggi(): int { getline(&let numero); return 0; } int main() {}";
    let analysis = analyze_source(source, ParseLimits::default());
    assert!(
        analysis.diagnostics.is_empty(),
        "{:?}",
        analysis.diagnostics
    );
    let prepared = prepare_execution(&analysis).unwrap();
    let mut reader = Cursor::new(b"12\n");
    let mut channel = StreamChannel {
        input: &mut reader,
        output: &mut Vec::new(),
    };
    let mut machine =
        Machine::create_machine(&analysis, &prepared, RuntimeLimits::default(), &mut channel);
    assert_eq!(
        machine.run_program().unwrap_err().kind.describe_error().0,
        "E0408"
    );
    drop(machine);
    assert_eq!(reader.position(), 0);
}

struct OversizedChannel;

impl RuntimeChannel for OversizedChannel {
    // ====== read_line ====== //
    fn read_line(&mut self, _: InputLimits) -> Result<String, ErrorKind> {
        Ok("12345".to_owned())
    }

    // ====== write_output ====== //
    fn write_output(&mut self, _: &str) -> Result<(), ErrorKind> {
        Ok(())
    }
}

// ====== test_input_rechecks_host_channel_text_quota_before_writing ====== //
#[test]
fn test_input_rechecks_host_channel_text_quota_before_writing() {
    let source = "int numero: i16 = 7; int main() { getline(&let numero); }";
    let analysis = analyze_source(source, ParseLimits::default());
    let prepared = prepare_execution(&analysis).unwrap();
    let limits = RuntimeLimits {
        maximum_text_bytes: 4,
        ..RuntimeLimits::default()
    };
    let mut channel = OversizedChannel;
    let mut machine = Machine::create_machine(&analysis, &prepared, limits, &mut channel);
    assert_eq!(
        machine.run_program().unwrap_err().kind.describe_error().0,
        "E0407"
    );
    assert_eq!(
        machine.read_binding("numero").unwrap().value,
        Value::Integer(7)
    );
}
