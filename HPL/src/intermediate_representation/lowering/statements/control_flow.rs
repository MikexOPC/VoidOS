use super::super::{LoweringResult, create_error, state::Builder};
use super::StatementWork;
use crate::abstract_syntax_tree::{StatementKind as SourceStatement, WhenPattern};
use crate::diagnostics::LoweringError;
use crate::integer_kind::parse_integer_literal;
use crate::intermediate_representation::{
    AccessMode, BinaryOperator, Binding, BindingOwner, Constant, Expression, ExpressionKind,
    InstructionKind, PrimitiveType,
};

impl Builder<'_> {
    // ====== schedule_control_statement ====== //
    pub fn schedule_control_statement(
        &mut self,
        identifier: usize,
        pending: &mut Vec<StatementWork>,
    ) -> LoweringResult<()> {
        let statement = &self.analysis.program.statements[identifier];
        match &statement.kind {
            SourceStatement::Block(children) => {
                self.store_instruction(identifier, InstructionKind::Block(children.clone()));
                self.enter_scope();
                pending.push(StatementWork::LeaveScope);
                pending.extend(
                    children
                        .iter()
                        .rev()
                        .map(|&child| StatementWork::Visit(child)),
                );
                Ok(())
            }
            SourceStatement::If { .. } => self.schedule_if(identifier, pending),
            SourceStatement::While { .. } => self.schedule_while(identifier, pending),
            SourceStatement::For { .. } => self.schedule_for(identifier, pending),
            SourceStatement::When { .. } => self.schedule_when(identifier, pending),
            _ => Err(create_error(LoweringError::Unsupported, statement.span)),
        }
    }

    // ====== schedule_if ====== //
    fn schedule_if(
        &mut self,
        identifier: usize,
        pending: &mut Vec<StatementWork>,
    ) -> LoweringResult<()> {
        let statement = &self.analysis.program.statements[identifier];
        let SourceStatement::If {
            condition,
            then_block,
            else_branch,
        } = &statement.kind
        else {
            return Err(create_error(LoweringError::Unsupported, statement.span));
        };
        let condition = self.lower_expression(*condition)?;
        self.store_instruction(
            identifier,
            InstructionKind::If {
                condition,
                then_block: *then_block,
                else_branch: *else_branch,
            },
        );
        if let Some(branch) = else_branch {
            pending.push(StatementWork::Visit(*branch));
        }
        pending.push(StatementWork::Visit(*then_block));
        Ok(())
    }

    // ====== schedule_while ====== //
    fn schedule_while(
        &mut self,
        identifier: usize,
        pending: &mut Vec<StatementWork>,
    ) -> LoweringResult<()> {
        let statement = &self.analysis.program.statements[identifier];
        let SourceStatement::While { condition, body } = &statement.kind else {
            return Err(create_error(LoweringError::Unsupported, statement.span));
        };
        let condition = self.lower_expression(*condition)?;
        self.store_instruction(
            identifier,
            InstructionKind::While {
                condition,
                body: *body,
            },
        );
        self.loops.push(identifier);
        pending.push(StatementWork::LeaveLoop);
        pending.push(StatementWork::Visit(*body));
        Ok(())
    }

    // ====== schedule_for ====== //
    fn schedule_for(
        &mut self,
        identifier: usize,
        pending: &mut Vec<StatementWork>,
    ) -> LoweringResult<()> {
        let statement = &self.analysis.program.statements[identifier];
        let SourceStatement::For {
            initializer,
            update,
            body,
            ..
        } = &statement.kind
        else {
            return Err(create_error(LoweringError::Unsupported, statement.span));
        };
        self.enter_scope();
        self.loops.push(identifier);
        pending.push(StatementWork::LeaveScope);
        pending.push(StatementWork::LeaveLoop);
        pending.push(StatementWork::Visit(*update));
        pending.push(StatementWork::Visit(*body));
        pending.push(StatementWork::FinishFor(identifier));
        pending.push(StatementWork::Visit(*initializer));
        Ok(())
    }

    // ====== finish_for_header ====== //
    pub fn finish_for_header(&mut self, identifier: usize) -> LoweringResult<()> {
        let statement = &self.analysis.program.statements[identifier];
        let SourceStatement::For {
            initializer,
            condition,
            update,
            body,
        } = &statement.kind
        else {
            return Err(create_error(LoweringError::Unsupported, statement.span));
        };
        let condition = self.lower_expression(*condition)?;
        self.store_instruction(
            identifier,
            InstructionKind::For {
                initializer: *initializer,
                condition,
                update: *update,
                body: *body,
            },
        );
        Ok(())
    }

    // ====== schedule_when ====== //
    fn schedule_when(
        &mut self,
        identifier: usize,
        pending: &mut Vec<StatementWork>,
    ) -> LoweringResult<()> {
        let span = self.analysis.program.statements[identifier].span;
        let SourceStatement::When { target, arms } =
            &self.analysis.program.statements[identifier].kind
        else {
            return Err(create_error(LoweringError::Unsupported, span));
        };
        let target_expr = self.lower_expression(*target)?;
        let target_type = self.output.expressions[target_expr].value_type;
        let owner = match self.current_function {
            Some(function_id) => BindingOwner::Local(function_id),
            None => BindingOwner::Global,
        };
        let binding_id = self.output.bindings.len();
        self.output.bindings.push(Binding {
            name: format!("__when_{identifier}"),
            value_type: target_type,
            is_constant: true,
            owner,
            access: AccessMode::Owned,
            span,
        });
        let declare_id = self.add_synthetic_instruction(
            InstructionKind::Declare {
                binding: binding_id,
                initializer: target_expr,
            },
            span,
        )?;
        let mut wildcard_body = None;
        let mut cases = Vec::new();
        for arm in arms {
            pending.push(StatementWork::Visit(arm.body));
            match &arm.pattern {
                WhenPattern::Wildcard => wildcard_body = Some(arm.body),
                WhenPattern::Variant { enum_name, variant } => {
                    let &val = self
                        .enum_variants
                        .get(&(enum_name.as_str(), variant.as_str()))
                        .ok_or_else(|| create_error(LoweringError::Unsupported, arm.span))?;
                    cases.push((val, arm.body, arm.span));
                }
                WhenPattern::Integer(text) => {
                    let val = parse_integer_literal(text)
                        .and_then(|v| i128::try_from(v).ok())
                        .ok_or_else(|| create_error(LoweringError::Unsupported, arm.span))?;
                    cases.push((val, arm.body, arm.span));
                }
                WhenPattern::NegativeInteger(text) => {
                    let val = parse_integer_literal(text)
                        .and_then(|v| i128::try_from(v).ok())
                        .map(|v| -v)
                        .ok_or_else(|| create_error(LoweringError::Unsupported, arm.span))?;
                    cases.push((val, arm.body, arm.span));
                }
            }
        }
        let mut else_branch = wildcard_body;
        for (val, body, arm_span) in cases.into_iter().rev() {
            let load = self.add_synthetic_expression(Expression {
                kind: ExpressionKind::Load(binding_id),
                value_type: target_type,
                span: arm_span,
            })?;
            let lit = self.add_synthetic_expression(Expression {
                kind: ExpressionKind::Constant(Constant::Integer(val)),
                value_type: target_type,
                span: arm_span,
            })?;
            let cond = self.add_synthetic_expression(Expression {
                kind: ExpressionKind::Binary {
                    operator: BinaryOperator::Equal,
                    left: load,
                    right: lit,
                },
                value_type: PrimitiveType::Boolean,
                span: arm_span,
            })?;
            let if_id = self.add_synthetic_instruction(
                InstructionKind::If {
                    condition: cond,
                    then_block: body,
                    else_branch,
                },
                arm_span,
            )?;
            else_branch = Some(if_id);
        }
        let mut children = vec![declare_id];
        if let Some(root) = else_branch {
            children.push(root);
        }
        self.store_instruction(identifier, InstructionKind::Block(children));
        Ok(())
    }
}
