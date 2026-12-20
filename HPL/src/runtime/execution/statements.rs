use crate::abstract_syntax_tree::{StatementId, StatementKind};
use crate::diagnostics::RuntimeError;
use crate::runtime::{ExecutionResult, frames::Binding, state::Machine, task::Task, value::Value};
use crate::semantic_analysis::ExpressionType;

impl Machine<'_> {
    // ====== execute_statement ====== //
    pub fn execute_statement(&mut self, identifier: StatementId) -> ExecutionResult<()> {
        match &self.analysis.program.statements[identifier].kind {
            StatementKind::Variable(_)
            | StatementKind::Assign { .. }
            | StatementKind::Call(_)
            | StatementKind::Return(Some(_)) => self.schedule_value_statement(identifier),
            StatementKind::Increment(name) => self.execute_increment(name),
            StatementKind::AssignField { .. } | StatementKind::AssignPath { .. } => {
                Err(self.create_error(RuntimeError::Unsupported))
            }
            StatementKind::Return(None) => self.finish_function(Value::Void),
            StatementKind::Break => self.finish_loop(),
            StatementKind::Continue => self.continue_loop(),
            StatementKind::Block(children) => {
                self.enter_scope()?;
                self.push_task(Task::LeaveScope)?;
                for &child in children.iter().rev() {
                    self.push_task(Task::Statement(child))?;
                }
                Ok(())
            }
            StatementKind::If { condition, .. } => {
                self.push_task(Task::Branch(identifier))?;
                self.push_task(Task::Evaluate(*condition))
            }
            StatementKind::While { .. } | StatementKind::For { .. } => self.start_loop(identifier),
            StatementKind::When { .. } => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }

    // ====== schedule_value_statement ====== //
    fn schedule_value_statement(&mut self, identifier: StatementId) -> ExecutionResult<()> {
        let (task, expression) = match &self.analysis.program.statements[identifier].kind {
            StatementKind::Variable(binding) => (Task::Declare(identifier), binding.initializer),
            StatementKind::Assign { value, .. } => (Task::Assign(identifier), *value),
            StatementKind::Call(expression) => (Task::DiscardValue, *expression),
            StatementKind::Return(Some(expression)) => (Task::ReturnValue(identifier), *expression),
            _ => return Err(self.create_error(RuntimeError::Unsupported)),
        };
        self.push_task(task)?;
        self.push_task(Task::Evaluate(expression))
    }

    // ====== execute_declaration ====== //
    pub fn execute_declaration(&mut self, identifier: StatementId) -> ExecutionResult<()> {
        let StatementKind::Variable(binding) = &self.analysis.program.statements[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let value = self.pop_value()?;
        self.declare_binding(
            &binding.name,
            Binding {
                value,
                value_type: ExpressionType::classify_declared_type(&binding.declared_type),
                is_constant: binding.is_constant,
            },
        )
    }

    // ====== execute_assignment ====== //
    pub fn execute_assignment(&mut self, identifier: StatementId) -> ExecutionResult<()> {
        let StatementKind::Assign { name, .. } = &self.analysis.program.statements[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let value = self.pop_value()?;
        self.write_binding(name, value)
    }

    // ====== execute_increment ====== //
    fn execute_increment(&mut self, name: &str) -> ExecutionResult<()> {
        let binding = self.read_binding(name)?;
        let Value::Integer(value) = binding.value else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let result = self.check_integer_result(value.checked_add(1), binding.value_type)?;
        self.write_binding(name, result)
    }

    // ====== execute_branch ====== //
    pub fn execute_branch(&mut self, identifier: StatementId) -> ExecutionResult<()> {
        let Value::Boolean(condition) = self.pop_value()? else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        let StatementKind::If {
            then_block,
            else_branch,
            ..
        } = self.analysis.program.statements[identifier].kind
        else {
            return Err(self.create_error(RuntimeError::Unsupported));
        };
        if condition {
            return self.push_task(Task::Statement(then_block));
        }
        if let Some(branch) = else_branch {
            self.push_task(Task::Statement(branch))?;
        }
        Ok(())
    }
}
