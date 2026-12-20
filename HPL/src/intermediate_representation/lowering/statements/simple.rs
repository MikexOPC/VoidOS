use super::super::{LoweringResult, create_error, scopes::BindingDeclaration, state::Builder};
use crate::abstract_syntax_tree::{AssignStep, StatementKind as SourceStatement};
use crate::diagnostics::{LoweringError, Span};
use crate::intermediate_representation::{
    AccessMode, BindingOwner, InstructionKind, PathStep, PrimitiveType,
};

impl Builder<'_> {
    // ====== lower_simple_statement ====== //
    pub fn lower_simple_statement(&mut self, identifier: usize) -> LoweringResult<()> {
        let statement = &self.analysis.program.statements[identifier];
        let kind = match &statement.kind {
            SourceStatement::Variable(_) => return self.lower_variable(identifier),
            SourceStatement::Assign { name, value } => InstructionKind::Store {
                binding: self.resolve_binding(name, statement.span)?,
                value: self.lower_expression(*value)?,
            },
            SourceStatement::AssignField {
                name,
                fields,
                value,
            } => {
                let binding = self.resolve_binding(name, statement.span)?;
                InstructionKind::StoreField {
                    binding,
                    path: self.resolve_field_path(
                        binding,
                        fields.iter().map(String::as_str),
                        statement.span,
                    )?,
                    value: self.lower_expression(*value)?,
                }
            }
            SourceStatement::AssignPath { name, steps, value } => {
                let binding = self.resolve_binding(name, statement.span)?;
                let path = self.lower_assign_path(binding, steps, statement.span)?;
                let value = self.lower_expression(*value)?;
                InstructionKind::StorePath {
                    binding,
                    path,
                    value,
                }
            }
            SourceStatement::Increment(name) => {
                InstructionKind::CheckedIncrement(self.resolve_binding(name, statement.span)?)
            }
            SourceStatement::Call(expression) => {
                InstructionKind::Evaluate(self.lower_expression(*expression)?)
            }
            SourceStatement::Return(expression) => InstructionKind::Return(
                expression
                    .map(|child| self.lower_expression(child))
                    .transpose()?,
            ),
            SourceStatement::Break => {
                InstructionKind::Break(self.read_loop_target(statement.span)?)
            }
            SourceStatement::Continue => {
                InstructionKind::Continue(self.read_loop_target(statement.span)?)
            }
            _ => return Err(create_error(LoweringError::Unsupported, statement.span)),
        };
        self.store_instruction(identifier, kind);
        Ok(())
    }

    // ====== lower_variable ====== //
    fn lower_variable(&mut self, identifier: usize) -> LoweringResult<()> {
        let statement = &self.analysis.program.statements[identifier];
        let SourceStatement::Variable(binding) = &statement.kind else {
            return Err(create_error(LoweringError::Unsupported, statement.span));
        };
        let initializer = self.lower_expression(binding.initializer)?;
        let owner = self
            .current_function
            .map_or(BindingOwner::Global, BindingOwner::Local);
        let binding = self.declare_binding(BindingDeclaration {
            name: &binding.name,
            declared_type: &binding.declared_type,
            is_constant: binding.is_constant,
            owner,
            access: AccessMode::Owned,
            span: statement.span,
        })?;
        self.store_instruction(
            identifier,
            InstructionKind::Declare {
                binding,
                initializer,
            },
        );
        Ok(())
    }

    // ====== lower_assign_path ====== //
    fn lower_assign_path(
        &mut self,
        binding: usize,
        steps: &[AssignStep],
        span: Span,
    ) -> LoweringResult<Vec<PathStep>> {
        let mut current = self.output.bindings[binding].value_type;
        let mut path = Vec::with_capacity(steps.len());
        for step in steps {
            match step {
                AssignStep::Field(field) => {
                    let index = self.find_struct_field_index(current, field, span)?;
                    let PrimitiveType::Struct(struct_id) = current else {
                        return Err(create_error(LoweringError::Unsupported, span));
                    };
                    current = self.output.structs[struct_id].fields[index].value_type;
                    path.push(PathStep::Field(index));
                }
                AssignStep::Index(index_expression) => {
                    let (PrimitiveType::Array { element, .. } | PrimitiveType::List(element)) =
                        current
                    else {
                        return Err(create_error(LoweringError::Unsupported, span));
                    };
                    let lowered_index = self.lower_expression(*index_expression)?;
                    current = element.to_primitive_type();
                    path.push(PathStep::Index(lowered_index));
                }
            }
        }
        Ok(path)
    }

    // ====== read_loop_target ====== //
    fn read_loop_target(&self, span: Span) -> LoweringResult<usize> {
        self.loops
            .last()
            .copied()
            .ok_or_else(|| create_error(LoweringError::Unsupported, span))
    }
}
