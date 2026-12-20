mod expressions;
mod graph;
mod statements;
use super::{
    BlockId, ControlFlowGraph, ControlFlowLimits, ControlFlowProgram, StepKind, Terminator,
    TerminatorKind, create_error,
};
use crate::diagnostics::{ControlFlowError, Diagnostic, Position, Span};
use crate::intermediate_representation::{
    Constant, Function, InstructionId, InstructionKind, IntermediateProgram, PrimitiveType,
};
use graph::{LoopContext, OpenBlock};

type ConversionResult<T> = Result<T, Diagnostic>;

#[derive(Default)]
struct Totals {
    blocks: usize,
    temporaries: usize,
    steps: usize,
}

struct Converter<'program> {
    program: &'program IntermediateProgram,
    limits: ControlFlowLimits,
    totals: Totals,
    temporaries: Vec<PrimitiveType>,
    blocks: Vec<OpenBlock>,
    current: BlockId,
    scope_depth: usize,
    loops: Vec<LoopContext>,
}

// ====== convert_to_control_flow ====== //
pub fn convert_to_control_flow(
    program: &IntermediateProgram,
    limits: ControlFlowLimits,
) -> Result<ControlFlowProgram, Diagnostic> {
    let mut converter = Converter {
        program,
        limits,
        totals: Totals::default(),
        temporaries: Vec::new(),
        blocks: Vec::new(),
        current: 0,
        scope_depth: 0,
        loops: Vec::new(),
    };
    let global_initialization = converter.convert_global_initialization()?;
    let mut functions = Vec::with_capacity(program.functions.len());
    for function in &program.functions {
        functions.push(converter.convert_function(function)?);
    }
    Ok(ControlFlowProgram {
        global_initialization,
        functions,
    })
}

impl Converter<'_> {
    // ====== convert_global_initialization ====== //
    fn convert_global_initialization(&mut self) -> ConversionResult<ControlFlowGraph> {
        let program = self.program;
        let span = program
            .global_variables
            .last()
            .map_or(Span::point(Position::default()), |&identifier| {
                program.instructions[identifier].span
            });
        self.begin_graph(span)?;
        self.convert_statements(&program.global_variables)?;
        self.terminate(Terminator {
            kind: TerminatorKind::Return(None),
            span,
        })?;
        self.finish_graph()
    }

    // ====== convert_function ====== //
    fn convert_function(&mut self, function: &Function) -> ConversionResult<ControlFlowGraph> {
        let program = self.program;
        let InstructionKind::Block(children) = &program.instructions[function.body].kind else {
            return Err(create_error(
                ControlFlowError::InvalidReference,
                function.span,
            ));
        };
        self.begin_graph(function.span)?;
        self.convert_statements(children)?;
        self.close_function(function)?;
        self.finish_graph()
    }

    // ====== close_function ====== //
    fn close_function(&mut self, function: &Function) -> ConversionResult<()> {
        if !self.is_open() {
            return Ok(());
        }
        let span = function.span;
        let kind = match (function.is_entry_point, function.result_type) {
            (true, PrimitiveType::Integer(kind)) => {
                let target = self.allocate_temporary(PrimitiveType::Integer(kind), span)?;
                let value = Constant::Integer(0);
                self.push_step(StepKind::LoadConstant { target, value }, span)?;
                TerminatorKind::Return(Some(target))
            }
            (true, _) => return Err(create_error(ControlFlowError::Unsupported, span)),
            (false, PrimitiveType::Void) => TerminatorKind::Return(None),
            (false, _) => TerminatorKind::Unreachable,
        };
        self.terminate(Terminator { kind, span })
    }

    // ====== find_loop ====== //
    fn find_loop(&self, instruction: InstructionId, span: Span) -> ConversionResult<LoopContext> {
        self.loops
            .iter()
            .rev()
            .find(|context| context.instruction == instruction)
            .copied()
            .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))
    }
}
