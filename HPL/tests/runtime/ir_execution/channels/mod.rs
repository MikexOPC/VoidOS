use language_compiler::diagnostics::{ErrorKind, InputError};
use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{
    ExecutionReport, InputLimits, IrExecutionLimits, RuntimeChannel, RuntimeLimits,
    execute_ir_source_with_io, execute_source_with_io,
};

type Executor = fn(&str, &mut dyn RuntimeChannel) -> ExecutionReport;
const EXECUTORS: [Executor; 2] = [execute_ast_channel, execute_ir_channel];

// ====== execute_ast_channel ====== //
fn execute_ast_channel(source: &str, channel: &mut dyn RuntimeChannel) -> ExecutionReport {
    execute_source_with_io(
        source,
        ParseLimits::default(),
        RuntimeLimits {
            maximum_text_bytes: 8,
            ..RuntimeLimits::default()
        },
        channel,
    )
}

// ====== execute_ir_channel ====== //
fn execute_ir_channel(source: &str, channel: &mut dyn RuntimeChannel) -> ExecutionReport {
    execute_ir_source_with_io(
        source,
        IrExecutionLimits {
            runtime: RuntimeLimits {
                maximum_text_bytes: 8,
                ..RuntimeLimits::default()
            },
            ..IrExecutionLimits::default()
        },
        channel,
    )
}

struct ReadFailureChannel {
    written: String,
}

impl RuntimeChannel for ReadFailureChannel {
    // ====== read_line ====== //
    fn read_line(&mut self, _: InputLimits) -> Result<String, ErrorKind> {
        assert_eq!(self.written, "Numero? ");
        Err(ErrorKind::Input(InputError::ReadFailure))
    }
    // ====== write_output ====== //
    fn write_output(&mut self, text: &str) -> Result<(), ErrorKind> {
        self.written.push_str(text);
        Ok(())
    }
}

// ====== test_ir_channels_receive_prompt_before_read_failures ====== //
#[test]
fn test_ir_channels_receive_prompt_before_read_failures() {
    for executor in EXECUTORS {
        let mut channel = ReadFailureChannel {
            written: String::new(),
        };
        let report = executor(
            "int main() { int numero = 0; print(\"Numero? \"); getline(&let numero); }",
            &mut channel,
        );
        assert_eq!(report.output, "Numero? ");
        assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0503");
    }
}

struct WriteFailureChannel;

impl RuntimeChannel for WriteFailureChannel {
    // ====== read_line ====== //
    fn read_line(&mut self, _: InputLimits) -> Result<String, ErrorKind> {
        panic!("input non previsto");
    }
    // ====== write_output ====== //
    fn write_output(&mut self, _: &str) -> Result<(), ErrorKind> {
        Err(ErrorKind::Input(InputError::WriteFailure))
    }
}

// ====== test_ir_propagates_output_failure_before_input ====== //
#[test]
fn test_ir_propagates_output_failure_before_input() {
    for executor in EXECUTORS {
        let report = executor(
            "int main() { print(\"prompt\"); getline(); }",
            &mut WriteFailureChannel,
        );
        assert!(report.output.is_empty());
        assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0505");
    }
}

struct OversizedChannel;

impl RuntimeChannel for OversizedChannel {
    // ====== read_line ====== //
    fn read_line(&mut self, _: InputLimits) -> Result<String, ErrorKind> {
        Ok("123456789".to_owned())
    }
    // ====== write_output ====== //
    fn write_output(&mut self, _: &str) -> Result<(), ErrorKind> {
        Ok(())
    }
}

// ====== test_ir_rechecks_text_quota_for_host_channels ====== //
#[test]
fn test_ir_rechecks_text_quota_for_host_channels() {
    for executor in EXECUTORS {
        for source in [
            "int main() { getline(); }",
            "int main() { int numero = 0; getline(&let numero); }",
        ] {
            let report = executor(source, &mut OversizedChannel);
            assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
        }
    }
}
