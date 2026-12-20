mod conversion;
mod limits;
mod model;
mod traversal;
mod verification;
use crate::diagnostics::{ControlFlowError, Diagnostic, ErrorKind, Span};
use crate::intermediate_representation::IntermediateProgram;
pub use conversion::convert_to_control_flow;
pub use limits::ControlFlowLimits;
pub use model::{
    Block, BlockId, BorrowKind, ControlFlowGraph, ControlFlowProgram, ENTRY_BLOCK, FlowPathStep,
    Step, StepKind, TemporaryId, Terminator, TerminatorKind,
};
pub use verification::{LastUse, find_last_binding_uses, verify_control_flow};

// ====== build_control_flow ====== //
pub fn build_control_flow(
    program: &IntermediateProgram,
    limits: ControlFlowLimits,
) -> Result<ControlFlowProgram, Diagnostic> {
    let flow = convert_to_control_flow(program, limits)?;
    verify_control_flow(program, &flow, limits)?;
    Ok(flow)
}

// ====== create_error ====== //
fn create_error(error: ControlFlowError, span: Span) -> Diagnostic {
    Diagnostic::new(ErrorKind::ControlFlow(error), span)
}
