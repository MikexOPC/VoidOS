use super::super::ir_execution::preflight::PreparedProgram;
use crate::diagnostics::{Diagnostic, ErrorKind, Position, RuntimeError, Span};
use crate::intermediate_representation::control_flow::{
    BlockId, ControlFlowGraph, ControlFlowProgram, ENTRY_BLOCK, TemporaryId, Terminator,
    TerminatorKind,
};
use crate::intermediate_representation::{FunctionId, IntermediateProgram};
use crate::runtime::{
    ExecutionResult, RuntimeChannel, RuntimeLimits, array::ArrayBudget, buffer::BufferBudget,
    structure::StructBudget, text::TextBudget, value::Value,
};
use std::collections::BTreeMap;

pub(super) struct Frame {
    pub function: Option<FunctionId>,
    pub block: BlockId,
    pub step: usize,
    pub temporaries: Vec<Option<Value>>,
    pub bindings: BTreeMap<usize, Value>,
    pub scopes: Vec<Vec<usize>>,
    pub return_target: Option<TemporaryId>,
}

pub(super) struct Machine<'program> {
    pub program: &'program IntermediateProgram,
    pub flow: &'program ControlFlowProgram,
    pub prepared: &'program PreparedProgram,
    pub channel: &'program mut dyn RuntimeChannel,
    pub limits: RuntimeLimits,
    pub frames: Vec<Frame>,
    pub globals: BTreeMap<usize, Value>,
    pub output: String,
    pub text_budget: TextBudget,
    pub buffer_budget: BufferBudget,
    pub array_budget: ArrayBudget,
    pub struct_budget: StructBudget,
    pub current_span: Span,
    pub live_bindings: usize,
    pub exit_code: u8,
    call_depth: usize,
    actions: usize,
}

impl<'program> Machine<'program> {
    // ====== create_machine ====== //
    pub fn create_machine(
        parts: (
            &'program IntermediateProgram,
            &'program ControlFlowProgram,
            &'program PreparedProgram,
        ),
        limits: RuntimeLimits,
        channel: &'program mut dyn RuntimeChannel,
    ) -> Self {
        let (program, flow, prepared) = parts;
        Self {
            program,
            flow,
            prepared,
            channel,
            limits,
            frames: Vec::new(),
            globals: BTreeMap::new(),
            output: String::new(),
            text_budget: TextBudget::default(),
            buffer_budget: BufferBudget::default(),
            array_budget: ArrayBudget::default(),
            struct_budget: StructBudget::default(),
            current_span: Span::point(Position::default()),
            live_bindings: 0,
            exit_code: 0,
            call_depth: 0,
            actions: 0,
        }
    }

    // ====== run_program ====== //
    pub fn run_program(&mut self) -> ExecutionResult<()> {
        self.push_frame(None, None);
        while !self.frames.is_empty() {
            self.advance()?;
        }
        Ok(())
    }

    // ====== create_error ====== //
    pub fn create_error(&self, error: RuntimeError) -> Diagnostic {
        Diagnostic::new(ErrorKind::Runtime(error), self.current_span)
    }

    // ====== read_graph ====== //
    pub fn read_graph(&self) -> &'program ControlFlowGraph {
        let function = self.frames.last().and_then(|frame| frame.function);
        match function {
            Some(identifier) => &self.flow.functions[identifier],
            None => &self.flow.global_initialization,
        }
    }

    // ====== advance ====== //
    fn advance(&mut self) -> ExecutionResult<()> {
        let graph = self.read_graph();
        let Some(frame) = self.frames.last_mut() else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let block = &graph.blocks[frame.block];
        let Some(step) = block.steps.get(frame.step) else {
            self.begin_action(block.terminator.span)?;
            return self.execute_terminator(&block.terminator);
        };
        frame.step += 1;
        self.begin_action(step.span)?;
        self.execute_step(step)
    }

    // ====== begin_action ====== //
    fn begin_action(&mut self, span: Span) -> ExecutionResult<()> {
        self.current_span = span;
        if self.actions >= self.limits.maximum_steps {
            return Err(self.create_error(RuntimeError::StepLimit));
        }
        self.actions += 1;
        Ok(())
    }

    // ====== execute_terminator ====== //
    fn execute_terminator(&mut self, terminator: &Terminator) -> ExecutionResult<()> {
        match terminator.kind {
            TerminatorKind::Jump(block) => self.move_to_block(block),
            TerminatorKind::Branch {
                condition,
                if_true,
                if_false,
            } => {
                let Value::Boolean(chosen) = self.take_temporary(condition)? else {
                    return Err(self.create_error(RuntimeError::Unsupported));
                };
                self.move_to_block(if chosen { if_true } else { if_false })
            }
            TerminatorKind::Return(operand) => {
                let value = match operand {
                    Some(temporary) => self.take_temporary(temporary)?,
                    None => Value::Void,
                };
                self.finish_frame(value)
            }
            TerminatorKind::Unreachable => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }

    // ====== move_to_block ====== //
    fn move_to_block(&mut self, block: BlockId) -> ExecutionResult<()> {
        let frame = self.frames.last_mut().ok_or_else(|| {
            Diagnostic::new(
                ErrorKind::Runtime(RuntimeError::Unsupported),
                self.current_span,
            )
        })?;
        frame.block = block;
        frame.step = 0;
        Ok(())
    }

    // ====== push_frame ====== //
    pub fn push_frame(&mut self, function: Option<FunctionId>, return_target: Option<TemporaryId>) {
        let temporaries = match function {
            Some(identifier) => self.flow.functions[identifier].temporaries.len(),
            None => self.flow.global_initialization.temporaries.len(),
        };
        self.frames.push(Frame {
            function,
            block: ENTRY_BLOCK,
            step: 0,
            temporaries: vec![None; temporaries],
            bindings: BTreeMap::new(),
            scopes: vec![Vec::new()],
            return_target,
        });
    }

    // ====== invoke_function ====== //
    pub fn invoke_function(
        &mut self,
        identifier: FunctionId,
        call: (Vec<Value>, Option<TemporaryId>),
    ) -> ExecutionResult<()> {
        let (arguments, return_target) = call;
        if self.call_depth >= self.limits.maximum_calls {
            return Err(self.create_error(RuntimeError::CallLimit));
        }
        let function = &self.program.functions[identifier];
        if function.parameters.len() != arguments.len() {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        self.push_frame(Some(identifier), return_target);
        self.call_depth += 1;
        for (&binding, value) in function.parameters.iter().zip(arguments) {
            self.declare_binding(binding, value)?;
        }
        Ok(())
    }

    // ====== finish_frame ====== //
    fn finish_frame(&mut self, value: Value) -> ExecutionResult<()> {
        let frame = self
            .frames
            .pop()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        self.live_bindings = self
            .live_bindings
            .checked_sub(frame.bindings.len())
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        let Some(function) = frame.function else {
            return self.invoke_function(self.prepared.entry, (Vec::new(), None));
        };
        self.call_depth -= 1;
        if function == self.prepared.entry {
            return self.complete_program(value);
        }
        self.deliver_result(frame.return_target, value)
    }

    // ====== deliver_result ====== //
    fn deliver_result(&mut self, target: Option<TemporaryId>, value: Value) -> ExecutionResult<()> {
        let error = self.create_error(RuntimeError::Unsupported);
        let target = target.ok_or(error.clone())?;
        let caller = self.frames.last_mut().ok_or(error)?;
        caller.temporaries[target] = Some(value);
        Ok(())
    }

    // ====== complete_program ====== //
    fn complete_program(&mut self, value: Value) -> ExecutionResult<()> {
        let Value::Integer(result) = value else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        self.exit_code =
            u8::try_from(result).map_err(|_| self.create_error(RuntimeError::InvalidExitCode))?;
        Ok(())
    }
}
