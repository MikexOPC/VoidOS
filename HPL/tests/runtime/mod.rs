mod arithmetic;
mod control_flow;
mod conversions;
mod diagnostics;
mod input_output;
mod ir_execution;
mod limits;
mod output;
mod programs;
#[path = "../standard_library/mod.rs"]
mod standard_library_cases;
mod text_parsing;
mod typed_input;
use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{ExecutionReport, RuntimeLimits, execute_source};

// ====== execute_program ====== //
fn execute_program(source: &str) -> ExecutionReport {
    execute_source(source, ParseLimits::default(), RuntimeLimits::default())
}

// ====== assert_program_output ====== //
fn assert_program_output(source: &str, expected: &str) {
    let report = execute_program(source);
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.output, expected);
}
