mod calls;
mod fields;
mod kinds;
mod literals;
use super::{LoweringResult, classification::classify_type, state::Builder};
use crate::abstract_syntax_tree::ExpressionKind as SourceExpression;
use crate::intermediate_representation::{Expression, ExpressionId};

enum ExpressionWork {
    Read(usize),
    ReadBorrowed(usize),
    Finish(usize),
    FinishBorrowed(usize),
}

impl Builder<'_> {
    // ====== lower_expression ====== //
    pub fn lower_expression(&mut self, identifier: usize) -> LoweringResult<ExpressionId> {
        let mut pending = vec![ExpressionWork::Read(identifier)];
        while let Some(work) = pending.pop() {
            match work {
                ExpressionWork::Read(child) => {
                    if self.expression_ids[child].is_none() {
                        self.schedule_expression(child, &mut pending);
                    }
                }
                ExpressionWork::ReadBorrowed(child) => {
                    if self.expression_ids[child].is_none() {
                        pending.push(ExpressionWork::FinishBorrowed(child));
                    }
                }
                ExpressionWork::Finish(child) => self.finish_expression(child)?,
                ExpressionWork::FinishBorrowed(child) => self.finish_borrowed_expression(child)?,
            }
        }
        self.read_expression_id(identifier)
    }

    // ====== schedule_expression ====== //
    fn schedule_expression(&self, identifier: usize, pending: &mut Vec<ExpressionWork>) {
        pending.push(ExpressionWork::Finish(identifier));
        match &self.analysis.program.expressions[identifier].kind {
            SourceExpression::Negate(child) => {
                if !matches!(
                    self.analysis.program.expressions[*child].kind,
                    SourceExpression::Integer(_)
                ) {
                    pending.push(ExpressionWork::Read(*child));
                }
            }
            SourceExpression::LogicalNot(child) | SourceExpression::BitwiseNot(child) => {
                pending.push(ExpressionWork::Read(*child));
            }
            SourceExpression::Binary { left, right, .. } => {
                pending.push(ExpressionWork::Read(*right));
                pending.push(ExpressionWork::Read(*left));
            }
            SourceExpression::Call { arguments, .. }
            | SourceExpression::ArrayLiteral(arguments) => {
                pending.extend(
                    arguments
                        .iter()
                        .rev()
                        .map(|&child| ExpressionWork::Read(child)),
                );
            }
            SourceExpression::ArrayRepeat { value, .. } => {
                pending.push(ExpressionWork::Read(*value));
            }
            SourceExpression::IndexAccess { array, index } => {
                pending.push(ExpressionWork::Read(*index));
                if is_binding_field_chain(&self.analysis.program.expressions, *array) {
                    pending.push(ExpressionWork::ReadBorrowed(*array));
                } else {
                    pending.push(ExpressionWork::Read(*array));
                }
            }
            SourceExpression::FieldAccess { object, .. }
                if !is_binding_field_chain(&self.analysis.program.expressions, *object) =>
            {
                pending.push(ExpressionWork::Read(*object));
            }
            _ => {}
        }
    }

    // ====== finish_expression ====== //
    fn finish_expression(&mut self, identifier: usize) -> LoweringResult<()> {
        let span = self.analysis.program.expressions[identifier].span;
        let value_type = classify_type(self.analysis.expression_types[identifier], span)?;
        let kind = self.lower_expression_kind(identifier)?;
        self.add_expression(
            identifier,
            Expression {
                kind,
                value_type,
                span,
            },
        )?;
        Ok(())
    }

    // ====== finish_borrowed_expression ====== //
    fn finish_borrowed_expression(&mut self, identifier: usize) -> LoweringResult<()> {
        let span = self.analysis.program.expressions[identifier].span;
        let value_type = classify_type(self.analysis.expression_types[identifier], span)?;
        let kind = match &self.analysis.program.expressions[identifier].kind {
            SourceExpression::Name(name) => {
                crate::intermediate_representation::ExpressionKind::SharedBorrow(
                    self.resolve_binding(name, span)?,
                )
            }
            SourceExpression::FieldAccess { .. } => self.lower_field_shared_borrow(identifier)?,
            _ => self.lower_expression_kind(identifier)?,
        };
        self.add_expression(
            identifier,
            Expression {
                kind,
                value_type,
                span,
            },
        )?;
        Ok(())
    }
}

// ====== is_binding_field_chain ====== //
pub(super) fn is_binding_field_chain(
    expressions: &[crate::abstract_syntax_tree::Expression],
    mut current: usize,
) -> bool {
    loop {
        match &expressions[current].kind {
            SourceExpression::FieldAccess { object, .. } => current = *object,
            SourceExpression::Name(_) => return true,
            _ => return false,
        }
    }
}
