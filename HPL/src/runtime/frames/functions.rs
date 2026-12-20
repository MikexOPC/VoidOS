use super::{Binding, Frame};
use crate::abstract_syntax_tree::{Function, StatementKind};
use crate::diagnostics::RuntimeError;
use crate::runtime::{ExecutionResult, state::Machine, task::Task, value::Value};
use crate::semantic_analysis::ExpressionType;
use std::collections::BTreeMap;

impl<'program> Machine<'program> {
    // ====== start_main ====== //
    pub fn start_main(&mut self) -> ExecutionResult<()> {
        self.push_task(Task::CompleteProgram)?;
        self.invoke_function(self.prepared.entry, &[])
    }

    // ====== invoke_function ====== //
    pub fn invoke_function(&mut self, index: usize, arguments: &[Value]) -> ExecutionResult<()> {
        if self.frames.len() >= self.limits.maximum_calls {
            return Err(self.create_error(RuntimeError::CallLimit));
        }
        let function = &self.analysis.program.functions[index];
        if arguments.len() != function.parameters.len() {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        self.frames.push(Frame {
            function_index: index,
            scopes: vec![BTreeMap::new()],
            loops: Vec::new(),
            task_base: self.tasks.len(),
            value_base: self.values.len(),
        });
        self.bind_parameters(function, arguments)?;
        self.push_task(Task::CompleteFunction)?;
        let StatementKind::Block(children) = &self.analysis.program.statements[function.body].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        for &child in children.iter().rev() {
            self.push_task(Task::Statement(child))?;
        }
        Ok(())
    }

    // ====== bind_parameters ====== //
    fn bind_parameters(
        &mut self,
        function: &'program Function,
        arguments: &[Value],
    ) -> ExecutionResult<()> {
        for (parameter, value) in function.parameters.iter().zip(arguments) {
            self.declare_binding(
                &parameter.name,
                Binding {
                    value: value.clone(),
                    value_type: ExpressionType::classify_declared_type(&parameter.declared_type),
                    is_constant: false,
                },
            )?;
        }
        Ok(())
    }

    // ====== finish_function ====== //
    pub fn finish_function(&mut self, value: Value) -> ExecutionResult<()> {
        let frame = self
            .frames
            .pop()
            .ok_or_else(|| self.create_error(RuntimeError::Unsupported))?;
        let count = frame
            .scopes
            .iter()
            .try_fold(0_usize, |count, scope| count.checked_add(scope.len()))
            .ok_or_else(|| self.create_error(RuntimeError::ResourceLimit))?;
        self.live_bindings = self
            .live_bindings
            .checked_sub(count)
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
        let function = &self.analysis.program.functions[frame.function_index];
        if function.is_entry_point {
            return self.finish_function(Value::Integer(0));
        }
        if function.return_type == "void" {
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
