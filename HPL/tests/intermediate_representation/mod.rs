mod bindings;
mod command_line;
mod control_flow;
mod control_flow_graph;
mod diagnostics;
mod expressions;
mod invariants;
mod memory;
mod robustness;
use language_compiler::intermediate_representation::{
    IntermediateProgram, LoweringLimits, lower_source,
};
use language_compiler::parser::ParseLimits;

// ====== lower_program ====== //
fn lower_program(source: &str) -> IntermediateProgram {
    let report = lower_source(source, ParseLimits::default(), LoweringLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let program = report.program.expect("IR completa");
    invariants::check_program(&program);
    program
}
