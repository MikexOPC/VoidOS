mod arithmetic;
mod calls;
mod constants;
mod expressions;
mod fields;
mod printing;
use super::{state::Machine, task::Task};
use crate::diagnostics::RuntimeError;
use crate::runtime::ExecutionResult;

impl Machine<'_> {
    // ====== execute_expression_task ====== //
    pub fn execute_expression_task(&mut self, task: Task) -> ExecutionResult<()> {
        match task {
            Task::Evaluate(identifier) => self.evaluate_expression(identifier),
            Task::Binary(identifier) => self.execute_binary(identifier),
            Task::Logical(identifier) => self.execute_logical(identifier),
            Task::Negate(identifier) => self.execute_negation(identifier),
            Task::LogicalNot(_) => self.execute_logical_not(),
            Task::BitwiseNot(identifier) => self.execute_bitwise_not(identifier),
            Task::Call(identifier) => self.execute_call(identifier),
            Task::Construct(identifier) => self.execute_construction(identifier),
            Task::ConstructArray(identifier) => self.execute_array_construction(identifier),
            Task::RepeatArray(identifier) => self.execute_array_repeat(identifier),
            Task::LoadIndex(identifier) => self.execute_load_index(identifier),
            Task::LoadFieldOf(identifier) => self.execute_load_field_of(identifier),
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }
}
