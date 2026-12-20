mod bindings;
mod bitset;
mod definitions;
mod references;
mod scopes;
mod typing;
use super::traversal::reverse_postorder;
use super::{ControlFlowGraph, ControlFlowLimits, ControlFlowProgram, create_error};
use crate::diagnostics::{ControlFlowError, Diagnostic, Position, Span};
use crate::intermediate_representation::{FunctionId, IntermediateProgram, PrimitiveType};
pub use bindings::{LastUse, find_last_binding_uses};

struct GraphSubject<'graph> {
    program: &'graph IntermediateProgram,
    graph: &'graph ControlFlowGraph,
    owner: Option<FunctionId>,
    result_type: PrimitiveType,
}

// ====== verify_control_flow ====== //
pub fn verify_control_flow(
    program: &IntermediateProgram,
    flow: &ControlFlowProgram,
    limits: ControlFlowLimits,
) -> Result<(), Diagnostic> {
    if flow.functions.len() != program.functions.len() {
        let span = Span::point(Position::default());
        return Err(create_error(ControlFlowError::InvalidReference, span));
    }
    let initialization = GraphSubject {
        program,
        graph: &flow.global_initialization,
        owner: None,
        result_type: PrimitiveType::Void,
    };
    verify_graph(&initialization, limits)?;
    for (identifier, (function, graph)) in program.functions.iter().zip(&flow.functions).enumerate()
    {
        let subject = GraphSubject {
            program,
            graph,
            owner: Some(identifier),
            result_type: function.result_type,
        };
        verify_graph(&subject, limits)?;
    }
    Ok(())
}

// ====== verify_graph ====== //
fn verify_graph(subject: &GraphSubject, limits: ControlFlowLimits) -> Result<(), Diagnostic> {
    references::check_references(subject.program, subject.graph, subject.result_type)?;
    let entry_depths = scopes::check_scope_depths(subject.graph)?;
    let order = reverse_postorder(subject.graph);
    definitions::check_definitions(subject.graph, &order, limits)?;
    bindings::check_binding_availability(subject, order, &entry_depths, limits)
}
