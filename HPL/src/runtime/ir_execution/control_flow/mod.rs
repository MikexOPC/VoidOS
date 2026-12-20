mod functions;
mod instructions;
mod loops;
mod scopes;
use super::{state::Machine, task::Task};
use crate::diagnostics::RuntimeError;
use crate::runtime::ExecutionResult;

impl Machine<'_> {
    // ====== execute_task ====== //
    pub fn execute_task(&mut self, task: Task) -> ExecutionResult<()> {
        match task {
            Task::Evaluate(_)
            | Task::Binary(_)
            | Task::Logical(_)
            | Task::Negate(_)
            | Task::LogicalNot(_)
            | Task::BitwiseNot(_)
            | Task::Call(_)
            | Task::Construct(_)
            | Task::ConstructArray(_)
            | Task::RepeatArray(_)
            | Task::LoadIndex(_)
            | Task::LoadFieldOf(_) => self.execute_expression_task(task),
            Task::LeaveScope => self.leave_scope(),
            Task::CompleteFunction => self.complete_function(),
            Task::StartMain => self.start_main(),
            Task::CompleteProgram => self.complete_program(),
            Task::DiscardValue => {
                self.pop_value()?;
                Ok(())
            }
            _ => self.execute_instruction_task(task),
        }
    }

    // ====== execute_instruction_task ====== //
    fn execute_instruction_task(&mut self, task: Task) -> ExecutionResult<()> {
        match task {
            Task::Instruction(identifier) => self.execute_instruction(identifier),
            Task::Declare(identifier) => self.execute_declaration(identifier),
            Task::Store(identifier) => self.execute_store(identifier),
            Task::StoreField(identifier) => self.execute_field_store(identifier),
            Task::StorePath(identifier) => self.execute_path_store(identifier),
            Task::Branch(identifier) => self.execute_branch(identifier),
            Task::LoopCheck(identifier) => self.check_loop(identifier),
            Task::LoopDecision(identifier) => self.decide_loop(identifier),
            Task::LoopStep(identifier) => self.step_loop(identifier),
            Task::ReturnValue(_) => {
                let value = self.pop_value()?;
                self.finish_function(value)
            }
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }
}
