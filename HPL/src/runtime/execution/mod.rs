mod arithmetic;
mod calls;
mod expressions;
mod printing;
mod statements;
mod text;
use crate::diagnostics::RuntimeError;
use crate::runtime::{ExecutionResult, state::Machine, task::Task};

impl Machine<'_> {
    // ====== execute_task ====== //
    pub fn execute_task(&mut self, task: Task) -> ExecutionResult<()> {
        match task {
            Task::Evaluate(_)
            | Task::Binary(_)
            | Task::Logical(_)
            | Task::Negate(_)
            | Task::Call(_) => self.execute_expression_task(task),
            Task::LeaveScope => self.leave_scope(),
            Task::CompleteFunction => self.complete_function(),
            Task::StartMain => self.start_main(),
            Task::CompleteProgram => self.complete_program(),
            Task::DiscardValue => {
                self.pop_value()?;
                Ok(())
            }
            _ => self.execute_statement_task(task),
        }
    }

    // ====== execute_expression_task ====== //
    fn execute_expression_task(&mut self, task: Task) -> ExecutionResult<()> {
        match task {
            Task::Evaluate(identifier) => self.evaluate_expression(identifier),
            Task::Binary(identifier) => self.execute_binary(identifier),
            Task::Logical(identifier) => self.execute_logical(identifier),
            Task::Negate(identifier) => self.execute_negation(identifier),
            Task::Call(identifier) => self.execute_call(identifier),
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }

    // ====== execute_statement_task ====== //
    fn execute_statement_task(&mut self, task: Task) -> ExecutionResult<()> {
        match task {
            Task::Statement(identifier) => self.execute_statement(identifier),
            Task::Declare(identifier) => self.execute_declaration(identifier),
            Task::Assign(identifier) => self.execute_assignment(identifier),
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
