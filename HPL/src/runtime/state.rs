use super::RuntimeChannel;
use super::frames::{Binding, Frame};
use super::preflight::PreparedProgram;
use super::task::Task;
use super::text::TextBudget;
use super::value::Value;
use super::{ExecutionResult, RuntimeLimits};
use crate::diagnostics::{Diagnostic, ErrorKind, Position, RuntimeError, Span};
use crate::semantic_analysis::AnalysisReport;
use std::collections::BTreeMap;

pub(super) struct Machine<'program> {
    pub analysis: &'program AnalysisReport,
    pub prepared: &'program PreparedProgram<'program>,
    pub frames: Vec<Frame<'program>>,
    pub globals: BTreeMap<&'program str, Binding>,
    pub tasks: Vec<Task>,
    pub values: Vec<Value>,
    pub output: String,
    pub channel: &'program mut dyn RuntimeChannel,
    pub text_budget: TextBudget,
    pub limits: RuntimeLimits,
    pub steps: usize,
    pub live_bindings: usize,
    pub current_span: Span,
    pub exit_code: u8,
}

impl<'program> Machine<'program> {
    // ====== create_machine ====== //
    pub fn create_machine(
        analysis: &'program AnalysisReport,
        prepared: &'program PreparedProgram<'program>,
        limits: RuntimeLimits,
        channel: &'program mut dyn RuntimeChannel,
    ) -> Self {
        Self {
            analysis,
            prepared,
            frames: Vec::new(),
            globals: BTreeMap::new(),
            tasks: Vec::new(),
            values: Vec::new(),
            output: String::new(),
            channel,
            text_budget: TextBudget::default(),
            limits,
            steps: 0,
            live_bindings: 0,
            current_span: Span::point(Position::default()),
            exit_code: 0,
        }
    }

    // ====== run_program ====== //
    pub fn run_program(&mut self) -> ExecutionResult<()> {
        self.push_task(Task::StartMain)?;
        for &identifier in self.analysis.program.global_variables.iter().rev() {
            self.push_task(Task::Statement(identifier))?;
        }
        while let Some(task) = self.tasks.pop() {
            if let Some(span) = task.read_span(&self.analysis.program) {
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
    pub fn create_error(&self, kind: RuntimeError) -> Diagnostic {
        Diagnostic::new(ErrorKind::Runtime(kind), self.current_span)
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
