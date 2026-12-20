use super::{Relocation, qualify_name, qualify_type_name, relocate_span};
use crate::abstract_syntax_tree::{AssignStep, Statement, StatementKind, WhenPattern};
use std::collections::BTreeMap;

// ====== relocate_statement ====== //
pub(super) fn relocate_statement(
    statement: &mut Statement,
    offsets: &Relocation,
    symbols: &BTreeMap<String, usize>,
) {
    relocate_span(&mut statement.span, offsets.source_offset);
    let expression_offset = offsets.expression_offset;
    match &mut statement.kind {
        StatementKind::Variable(binding) => {
            binding.name = qualify_name(offsets.module, &binding.name);
            qualify_type_name(&mut binding.declared_type, symbols);
            binding.initializer += expression_offset;
        }
        StatementKind::Assign { name, value } => {
            *name = qualify_name(offsets.module, name);
            *value += expression_offset;
        }
        StatementKind::AssignField { name, value, .. } => {
            *name = qualify_name(offsets.module, name);
            *value += expression_offset;
        }
        StatementKind::AssignPath { name, steps, value } => {
            *name = qualify_name(offsets.module, name);
            for step in steps {
                if let AssignStep::Index(index) = step {
                    *index += expression_offset;
                }
            }
            *value += expression_offset;
        }
        StatementKind::Increment(name) => *name = qualify_name(offsets.module, name),
        StatementKind::Call(expression) | StatementKind::Return(Some(expression)) => {
            *expression += expression_offset
        }
        StatementKind::Block(children) => children
            .iter_mut()
            .for_each(|child| *child += offsets.statement_offset),
        _ => relocate_control_flow(&mut statement.kind, offsets, symbols),
    }
}

// ====== relocate_control_flow ====== //
fn relocate_control_flow(
    kind: &mut StatementKind,
    offsets: &Relocation,
    symbols: &BTreeMap<String, usize>,
) {
    match kind {
        StatementKind::If { condition, .. }
        | StatementKind::While { condition, .. }
        | StatementKind::For { condition, .. } => *condition += offsets.expression_offset,
        StatementKind::When { target, arms } => {
            *target += offsets.expression_offset;
            for arm in arms {
                if let WhenPattern::Variant { enum_name, .. } = &mut arm.pattern {
                    *enum_name = qualify_name(
                        *symbols.get(enum_name).unwrap_or(&offsets.module),
                        enum_name,
                    );
                }
            }
        }
        _ => {}
    }
    relocate_blocks(kind, offsets.statement_offset);
}

// ====== relocate_blocks ====== //
fn relocate_blocks(kind: &mut StatementKind, statement_offset: usize) {
    match kind {
        StatementKind::If {
            then_block,
            else_branch,
            ..
        } => {
            *then_block += statement_offset;
            else_branch
                .iter_mut()
                .for_each(|branch| *branch += statement_offset);
        }
        StatementKind::While { body, .. } => *body += statement_offset,
        StatementKind::For {
            initializer,
            update,
            body,
            ..
        } => {
            *initializer += statement_offset;
            *update += statement_offset;
            *body += statement_offset;
        }
        StatementKind::When { arms, .. } => {
            for arm in arms {
                arm.body += statement_offset;
            }
        }
        _ => {}
    }
}
