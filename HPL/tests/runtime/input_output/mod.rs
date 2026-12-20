mod diagnostic_cases;
mod input_cases;
mod io_cases;
mod limit_cases;
mod text_cases;
use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{
    ExecutionReport, RuntimeLimits, StreamChannel, execute_source_with_io,
};
use std::io::Cursor;

// ====== execute_input ====== //
fn execute_input(source: &str, input: &[u8], limits: RuntimeLimits) -> ExecutionReport {
    let mut reader = Cursor::new(input);
    let mut output = Vec::new();
    let report = execute_source_with_io(
        source,
        ParseLimits::default(),
        limits,
        &mut StreamChannel {
            input: &mut reader,
            output: &mut output,
        },
    );
    assert_eq!(output, report.output.as_bytes());
    report
}

// ====== assert_input_output ====== //
fn assert_input_output(source: &str, input: &[u8], expected: &str) {
    let report = execute_input(source, input, RuntimeLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.output, expected);
}
