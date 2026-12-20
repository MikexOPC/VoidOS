mod arithmetic;
mod channels;
mod command_line;
mod control_flow;
mod flow;
mod input_output;
mod limits;
mod programs;
use language_compiler::diagnostics::{ErrorKind, RuntimeError};
use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{
    ExecutionReport, FlowExecutionLimits, IrExecutionLimits, RuntimeLimits, StreamChannel,
    execute_flow_source_with_io, execute_ir_source_with_io, execute_source_with_io,
};
use std::io::Cursor;

pub(super) struct Observation {
    report: ExecutionReport,
    consumed: u64,
    written: Vec<u8>,
}

// ====== observe_ast ====== //
fn observe_ast(source: &str, input: &[u8], limits: RuntimeLimits) -> Observation {
    let mut reader = Cursor::new(input);
    let mut written = Vec::new();
    let report = execute_source_with_io(
        source,
        ParseLimits::default(),
        limits,
        &mut StreamChannel {
            input: &mut reader,
            output: &mut written,
        },
    );
    Observation {
        report,
        consumed: reader.position(),
        written,
    }
}

// ====== observe_ir ====== //
fn observe_ir(source: &str, input: &[u8], limits: RuntimeLimits) -> Observation {
    let mut reader = Cursor::new(input);
    let mut written = Vec::new();
    let report = execute_ir_source_with_io(
        source,
        IrExecutionLimits {
            runtime: limits,
            ..IrExecutionLimits::default()
        },
        &mut StreamChannel {
            input: &mut reader,
            output: &mut written,
        },
    );
    Observation {
        report,
        consumed: reader.position(),
        written,
    }
}

// ====== observe_flow ====== //
fn observe_flow(source: &str, input: &[u8], limits: RuntimeLimits) -> Observation {
    let mut reader = Cursor::new(input);
    let mut written = Vec::new();
    let report = execute_flow_source_with_io(
        source,
        FlowExecutionLimits {
            runtime: limits,
            ..FlowExecutionLimits::default()
        },
        &mut StreamChannel {
            input: &mut reader,
            output: &mut written,
        },
    );
    Observation {
        report,
        consumed: reader.position(),
        written,
    }
}

// ====== assert_same_observation ====== //
fn assert_same_observation(actual: &Observation, expected: &Observation, source: &str) {
    assert_eq!(actual.report.output, expected.report.output, "{source}");
    assert_eq!(
        actual.report.diagnostics, expected.report.diagnostics,
        "{source}"
    );
    assert_eq!(
        actual.report.exit_code, expected.report.exit_code,
        "{source}"
    );
    assert_eq!(actual.consumed, expected.consumed, "{source}");
    assert_eq!(actual.written, expected.written, "{source}");
    assert_eq!(actual.written, actual.report.output.as_bytes());
}

// ====== is_comparable_with_flow ====== //
fn is_comparable_with_flow(expected: &Observation, limits: RuntimeLimits) -> bool {
    let defaults = RuntimeLimits::default();
    let is_step_limit = expected
        .report
        .diagnostics
        .iter()
        .any(|error| error.kind == ErrorKind::Runtime(RuntimeError::StepLimit));
    !is_step_limit
        && limits.maximum_tasks == defaults.maximum_tasks
        && limits.maximum_values == defaults.maximum_values
}

// ====== compare_engines ====== //
fn compare_engines(source: &str, input: &[u8], limits: RuntimeLimits) -> ExecutionReport {
    let expected = observe_ast(source, input, limits);
    let actual = observe_ir(source, input, limits);
    assert_eq!(actual.report.output, expected.report.output, "{source}");
    assert_eq!(
        actual.report.diagnostics, expected.report.diagnostics,
        "{source}"
    );
    assert_eq!(
        actual.report.exit_code, expected.report.exit_code,
        "{source}"
    );
    assert_eq!(actual.consumed, expected.consumed, "{source}");
    assert_eq!(actual.written, expected.written, "{source}");
    assert_eq!(actual.written, actual.report.output.as_bytes());
    if is_comparable_with_flow(&expected, limits) {
        let flow = observe_flow(source, input, limits);
        assert_same_observation(&flow, &expected, source);
    }
    actual.report
}

// ====== assert_same_output ====== //
fn assert_same_output(source: &str, input: &[u8], expected: &str) {
    let report = compare_engines(source, input, RuntimeLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.output, expected);
}
