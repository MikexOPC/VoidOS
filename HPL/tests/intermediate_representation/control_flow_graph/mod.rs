mod bindings;
mod control;
mod conversion;
mod handmade;
mod ownership;
mod rejections;
mod robustness;
mod verification;
use language_compiler::diagnostics::{ControlFlowError, Diagnostic, ErrorKind};
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowLimits, ControlFlowProgram, build_control_flow, convert_to_control_flow,
};
use language_compiler::intermediate_representation::{
    IntermediateProgram, LoweringLimits, lower_source,
};
use language_compiler::parser::ParseLimits;

// ====== lower_program ====== //
fn lower_program(source: &str) -> IntermediateProgram {
    let report = lower_source(source, ParseLimits::default(), LoweringLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    report.program.expect("IR completa")
}

// ====== convert_source ====== //
fn convert_source(source: &str) -> (IntermediateProgram, ControlFlowProgram) {
    let program = lower_program(source);
    let flow = build_control_flow(&program, ControlFlowLimits::default())
        .unwrap_or_else(|error| panic!("{source}: {error:?}"));
    (program, flow)
}

// ====== convert_error ====== //
fn convert_error(source: &str, limits: ControlFlowLimits) -> Diagnostic {
    let program = lower_program(source);
    convert_to_control_flow(&program, limits).expect_err("conversione rifiutata")
}

// ====== flow_error_kind ====== //
fn flow_error_kind(error: ControlFlowError) -> ErrorKind {
    ErrorKind::ControlFlow(error)
}
