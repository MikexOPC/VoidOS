use super::{Relocation, is_builtin, qualify_name, relocate_span};
use crate::abstract_syntax_tree::{Expression, ExpressionKind};
use std::collections::BTreeMap;

// ====== relocate_expression ====== //
pub(super) fn relocate_expression(
    expression: &mut Expression,
    relocation: &Relocation,
    symbols: &BTreeMap<String, usize>,
) {
    relocate_span(&mut expression.span, relocation.source_offset);
    match &mut expression.kind {
        ExpressionKind::Name(name) => {
            *name = qualify_name(*symbols.get(name).unwrap_or(&relocation.module), name);
        }
        ExpressionKind::MutableAccess(name) | ExpressionKind::SharedAccess(name) => {
            *name = qualify_name(relocation.module, name)
        }
        ExpressionKind::MutableFieldAccess { name, .. }
        | ExpressionKind::SharedFieldAccess { name, .. } => {
            *name = qualify_name(relocation.module, name)
        }
        ExpressionKind::FieldAccess { object, .. } => *object += relocation.expression_offset,
        ExpressionKind::Negate(operand)
        | ExpressionKind::LogicalNot(operand)
        | ExpressionKind::BitwiseNot(operand) => *operand += relocation.expression_offset,
        ExpressionKind::Binary { left, right, .. } => {
            *left += relocation.expression_offset;
            *right += relocation.expression_offset;
        }
        ExpressionKind::Call { name, arguments } => {
            if !is_builtin(name) {
                *name = qualify_name(*symbols.get(name).unwrap_or(&relocation.module), name);
            }
            for argument in arguments {
                *argument += relocation.expression_offset;
            }
        }
        ExpressionKind::ArrayLiteral(elements) => {
            for element in elements {
                *element += relocation.expression_offset;
            }
        }
        ExpressionKind::ArrayRepeat { value, .. } => *value += relocation.expression_offset,
        ExpressionKind::IndexAccess { array, index } => {
            *array += relocation.expression_offset;
            *index += relocation.expression_offset;
        }
        _ => {}
    }
}
