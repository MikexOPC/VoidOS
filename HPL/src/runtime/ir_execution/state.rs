use super::{frame::Frame, preflight::PreparedProgram, task::Task};
use crate::diagnostics::{Diagnostic, ErrorKind, Position, RuntimeError, Span};
use crate::intermediate_representation::IntermediateProgram;
use crate::runtime::{
    ExecutionResult, RuntimeChannel, RuntimeLimits, array::ArrayBudget, buffer::BufferBudget,
    structure::StructBudget, text::TextBudget, value::Value,
};
use std::collections::BTreeMap;

pub(super) struct Machine<'program> {
    pub program: &'program IntermediateProgram,
    pub prepared: &'program PreparedProgram,
    pub channel: &'program mut dyn RuntimeChannel,
    pub limits: RuntimeLimits,
    pub frames: Vec<Frame>,
    pub globals: BTreeMap<usize, Value>,
    pub tasks: Vec<Task>,
    pub values: Vec<Value>,
    pub output: String,
    pub text_budget: TextBudget,
    pub buffer_budget: BufferBudget,
    pub array_budget: ArrayBudget,
    pub struct_budget: StructBudget,
    pub current_span: Span,
    pub live_bindings: usize,
    pub exit_code: u8,
    steps: usize,
}

impl<'program> Machine<'program> {
    // ====== create_machine ====== //
    pub fn create_machine(
        program: &'program IntermediateProgram,
        prepared: &'program PreparedProgram,
        limits: RuntimeLimits,
        channel: &'program mut dyn RuntimeChannel,
    ) -> Self {
        Self {
            program,
            prepared,
            limits,
            channel,
            frames: Vec::new(),
            globals: BTreeMap::new(),
            tasks: Vec::new(),
            values: Vec::new(),
            output: String::new(),
            text_budget: TextBudget::default(),
            buffer_budget: BufferBudget::default(),
            array_budget: ArrayBudget::default(),
            struct_budget: StructBudget::default(),
            current_span: Span::point(Position::default()),
            live_bindings: 0,
            exit_code: 0,
            steps: 0,
        }
    }

    // ====== run_program ====== //
    pub fn run_program(&mut self) -> ExecutionResult<()> {
        self.push_task(Task::StartMain)?;
        for &identifier in self.program.global_variables.iter().rev() {
            self.push_task(Task::Instruction(identifier))?;
        }
        while let Some(task) = self.tasks.pop() {
            if let Some(span) = task.read_span(self.program) {
                self.current_span = span;
            }
            if self.steps >= self.limits.maximum_steps {
                return Err(self.create_error(RuntimeError::StepLimit));
            }
            self.steps = self
                .steps
                .checked_add(1)
                .ok_or_else(|| self.create_error(RuntimeError::StepLimit))?;
            self.execute_task(task)?;
        }
        Ok(())
    }

    // ====== create_error ====== //
    pub fn create_error(&self, error: RuntimeError) -> Diagnostic {
        Diagnostic::new(ErrorKind::Runtime(error), self.current_span)
    }

    // ====== push_task ====== //
    pub fn push_task(&mut self, task: Task) -> ExecutionResult<()> {
        if self.tasks.len() >= self.limits.maximum_tasks {
            return Err(self.create_error(RuntimeError::ResourceLimit));
        }
        self.tasks.push(task);
        Ok(())
    }

    // ====== push_value ====== //
    pub fn push_value(&mut self, value: Value) -> ExecutionResult<()> {
        if self.values.len() >= self.limits.maximum_values {
            return Err(self.create_error(RuntimeError::ResourceLimit));
        }
        self.values.push(value);
        Ok(())
    }

    // ====== pop_value ====== //
    pub fn pop_value(&mut self) -> ExecutionResult<Value> {
        self.values
            .pop()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))
    }
}
