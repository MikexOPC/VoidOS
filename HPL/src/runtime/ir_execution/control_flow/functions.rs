use super::super::{frame::Frame, state::Machine, task::Task};
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::{InstructionKind, PrimitiveType};
use crate::runtime::{ExecutionResult, value::Value};
use std::collections::BTreeMap;

impl Machine<'_> {
    // ====== start_main ====== //
    pub fn start_main(&mut self) -> ExecutionResult<()> {
        self.push_task(Task::CompleteProgram)?;
        self.invoke_function(self.prepared.entry, &[])
    }

    // ====== invoke_function ====== //
    pub fn invoke_function(
        &mut self,
        identifier: usize,
        arguments: &[Value],
    ) -> ExecutionResult<()> {
        if self.frames.len() >= self.limits.maximum_calls {
            return Err(self.create_error(RuntimeError::CallLimit));
        }
        let function = &self.program.functions[identifier];
        if function.parameters.len() != arguments.len() {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        self.frames.push(Frame {
            function: identifier,
            bindings: BTreeMap::new(),
            scopes: vec![Vec::new()],
            loops: Vec::new(),
            task_base: self.tasks.len(),
            value_base: self.values.len(),
        });
        for (&binding, value) in function.parameters.iter().zip(arguments) {
            self.declare_binding(binding, value.clone())?;
        }
        self.schedule_function_body(function.body)
    }

    // ====== schedule_function_body ====== //
    fn schedule_function_body(&mut self, identifier: usize) -> ExecutionResult<()> {
        self.push_task(Task::CompleteFunction)?;
        let InstructionKind::Block(children) = &self.program.instructions[identifier].kind else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        for &child in children.iter().rev() {
            self.push_task(Task::Instruction(child))?;
        }
        Ok(())
    }

    // ====== finish_function ====== //
    pub fn finish_function(&mut self, value: Value) -> ExecutionResult<()> {
        let frame = self
            .frames
            .pop()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        self.live_bindings = self
            .live_bindings
            .checked_sub(frame.bindings.len())
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        self.tasks.truncate(frame.task_base);
        self.values.truncate(frame.value_base);
        self.push_value(value)
    }

    // ====== complete_function ====== //
    pub fn complete_function(&mut self) -> ExecutionResult<()> {
        let frame = self
            .frames
            .last()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        let function = &self.program.functions[frame.function];
        if function.is_entry_point {
            return self.finish_function(Value::Integer(0));
        }
        if function.result_type == PrimitiveType::Void {
            return self.finish_function(Value::Void);
        }
        Err(self.create_error(RuntimeError::Unsupported))
    }

    // ====== complete_program ====== //
    pub fn complete_program(&mut self) -> ExecutionResult<()> {
        let Value::Integer(result) = self.pop_value()? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        self.exit_code =
            u8::try_from(result).map_err(|_| self.create_error(RuntimeError::InvalidExitCode))?;
        Ok(())
    }
}
