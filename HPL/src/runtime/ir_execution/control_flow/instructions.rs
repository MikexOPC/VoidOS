use super::super::{state::Machine, task::Task};
use crate::diagnostics::RuntimeError;
use crate::intermediate_representation::{InstructionKind, PathStep};
use crate::runtime::{ExecutionResult, value::Value};

impl Machine<'_> {
    // ====== execute_instruction ====== //
    pub fn execute_instruction(&mut self, identifier: usize) -> ExecutionResult<()> {
        match &self.program.instructions[identifier].kind {
            InstructionKind::Declare { .. }
            | InstructionKind::Store { .. }
            | InstructionKind::StoreField { .. }
            | InstructionKind::Evaluate(_)
            | InstructionKind::Return(Some(_)) => self.schedule_value_instruction(identifier),
            InstructionKind::StorePath { .. } => self.schedule_path_store(identifier),
            InstructionKind::CheckedIncrement(binding) => self.execute_increment(*binding),
            InstructionKind::Return(None) => self.finish_function(Value::Void),
            InstructionKind::Break(_) | InstructionKind::Continue(_) => {
                self.execute_loop_exit(identifier)
            }
            InstructionKind::Block(children) => {
                self.enter_scope()?;
                self.push_task(Task::LeaveScope)?;
                for &child in children.iter().rev() {
                    self.push_task(Task::Instruction(child))?;
                }
                Ok(())
            }
            InstructionKind::If { condition, .. } => {
                self.push_task(Task::Branch(identifier))?;
                self.push_task(Task::Evaluate(*condition))
            }
            InstructionKind::While { .. } | InstructionKind::For { .. } => {
                self.start_loop(identifier)
            }
        }
    }

    // ====== execute_loop_exit ====== //
    fn execute_loop_exit(&mut self, identifier: usize) -> ExecutionResult<()> {
        match self.program.instructions[identifier].kind {
            InstructionKind::Break(target) => {
                self.check_loop_target(target)?;
                self.finish_loop()
            }
            InstructionKind::Continue(target) => {
                self.check_loop_target(target)?;
                self.continue_loop()
            }
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }

    // ====== schedule_value_instruction ====== //
    fn schedule_value_instruction(&mut self, identifier: usize) -> ExecutionResult<()> {
        let (task, expression) = match self.program.instructions[identifier].kind {
            InstructionKind::Declare { initializer, .. } => {
                (Task::Declare(identifier), initializer)
            }
            InstructionKind::Store { value, .. } => (Task::Store(identifier), value),
            InstructionKind::StoreField { value, .. } => (Task::StoreField(identifier), value),
            InstructionKind::Evaluate(expression) => (Task::DiscardValue, expression),
            InstructionKind::Return(Some(expression)) => {
                (Task::ReturnValue(identifier), expression)
            }
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        };
        self.push_task(task)?;
        self.push_task(Task::Evaluate(expression))
    }

    // ====== schedule_path_store ====== //
    fn schedule_path_store(&mut self, identifier: usize) -> ExecutionResult<()> {
        let InstructionKind::StorePath { path, value, .. } =
            &self.program.instructions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        self.push_task(Task::StorePath(identifier))?;
        self.push_task(Task::Evaluate(*value))?;
        for step in path.iter().rev() {
            if let PathStep::Index(index) = step {
                self.push_task(Task::Evaluate(*index))?;
            }
        }
        Ok(())
    }

    // ====== execute_declaration ====== //
    pub fn execute_declaration(&mut self, identifier: usize) -> ExecutionResult<()> {
        let InstructionKind::Declare { binding, .. } = self.program.instructions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let value = self.pop_value()?;
        self.declare_binding(binding, value)
    }

    // ====== execute_store ====== //
    pub fn execute_store(&mut self, identifier: usize) -> ExecutionResult<()> {
        let InstructionKind::Store { binding, .. } = self.program.instructions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let value = self.pop_value()?;
        self.write_binding(binding, value)
    }

    // ====== execute_increment ====== //
    fn execute_increment(&mut self, identifier: usize) -> ExecutionResult<()> {
        let Value::Integer(value) = self.read_binding(identifier)? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let value = self.check_integer_result(
            value.checked_add(1),
            self.program.bindings[identifier].value_type,
        )?;
        self.write_binding(identifier, value)
    }

    // ====== execute_branch ====== //
    pub fn execute_branch(&mut self, identifier: usize) -> ExecutionResult<()> {
        let Value::Boolean(condition) = self.pop_value()? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let InstructionKind::If {
            then_block,
            else_branch,
            ..
        } = self.program.instructions[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if condition {
            return self.push_task(Task::Instruction(then_block));
        }
        if let Some(branch) = else_branch {
            self.push_task(Task::Instruction(branch))?;
        }
        Ok(())
    }
}
