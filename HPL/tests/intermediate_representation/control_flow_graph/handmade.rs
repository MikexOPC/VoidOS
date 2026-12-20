use super::convert_source;
use language_compiler::diagnostics::{ControlFlowError, ErrorKind, Position, Span};
use language_compiler::integer_kind::IntegerKind;
use language_compiler::intermediate_representation::control_flow::{
    Block, ControlFlowGraph, ControlFlowLimits, ControlFlowProgram, Step, StepKind, Terminator,
    TerminatorKind, verify_control_flow,
};
use language_compiler::intermediate_representation::{
    Constant, IntermediateProgram, PrimitiveType,
};

pub(super) const INTEGER: PrimitiveType = PrimitiveType::Integer(IntegerKind::I32);

// ====== no_span ====== //
pub(super) fn no_span() -> Span {
    Span::point(Position::default())
}

// ====== step ====== //
pub(super) fn step(kind: StepKind) -> Step {
    Step {
        kind,
        span: no_span(),
    }
}

// ====== end ====== //
pub(super) fn end(kind: TerminatorKind) -> Terminator {
    Terminator {
        kind,
        span: no_span(),
    }
}

// ====== load_integer ====== //
pub(super) fn load_integer(target: usize) -> Step {
    step(StepKind::LoadConstant {
        target,
        value: Constant::Integer(1),
    })
}

// ====== load_boolean ====== //
pub(super) fn load_boolean(target: usize) -> Step {
    step(StepKind::LoadConstant {
        target,
        value: Constant::Boolean(true),
    })
}

// ====== block ====== //
pub(super) fn block(steps: Vec<Step>, kind: TerminatorKind) -> Block {
    Block {
        steps,
        terminator: end(kind),
    }
}

// ====== replace_main_graph_of ====== //
pub(super) fn replace_main_graph_of(
    source: &str,
    temporaries: Vec<PrimitiveType>,
    blocks: Vec<Block>,
) -> (IntermediateProgram, ControlFlowProgram) {
    let (program, mut flow) = convert_source(source);
    let main = program
        .functions
        .iter()
        .position(|function| function.is_entry_point)
        .expect("main presente");
    flow.functions[main] = ControlFlowGraph {
        temporaries,
        blocks,
    };
    (program, flow)
}

// ====== replace_main_graph ====== //
pub(super) fn replace_main_graph(
    temporaries: Vec<PrimitiveType>,
    blocks: Vec<Block>,
) -> (IntermediateProgram, ControlFlowProgram) {
    replace_main_graph_of("int main() {}", temporaries, blocks)
}

// ====== verify_error ====== //
pub(super) fn verify_error(
    case: (IntermediateProgram, ControlFlowProgram),
    limits: ControlFlowLimits,
) -> ControlFlowError {
    let (program, flow) = case;
    let error = verify_control_flow(&program, &flow, limits).expect_err("grafo rifiutato");
    match error.kind {
        ErrorKind::ControlFlow(kind) => kind,
        other => panic!("errore inatteso: {other:?}"),
    }
}

// ====== verify_valid ====== //
pub(super) fn verify_valid(case: (IntermediateProgram, ControlFlowProgram)) {
    let (program, flow) = case;
    verify_control_flow(&program, &flow, ControlFlowLimits::default())
        .unwrap_or_else(|error| panic!("{error:?}"));
}
