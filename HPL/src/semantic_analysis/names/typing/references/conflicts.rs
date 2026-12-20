use super::super::super::Resolver;
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::diagnostics::SemanticError;

impl Resolver<'_, '_> {
    // ====== check_argument_conflicts ====== //
    pub fn check_argument_conflicts(&mut self, arguments: &[ExpressionId]) -> bool {
        let uses: Vec<Vec<(&str, bool)>> = arguments
            .iter()
            .map(|&argument| self.collect_argument_uses(argument))
            .collect();
        for later in 1..uses.len() {
            for earlier in 0..later {
                if has_borrow_conflict(&uses[earlier], &uses[later]) {
                    let span = self.program.expressions[arguments[later]].span;
                    self.report_error(SemanticError::ReferenceConflict, span);
                    return false;
                }
            }
        }
        true
    }

    // ====== collect_argument_uses ====== //
    fn collect_argument_uses(&self, root: ExpressionId) -> Vec<(&str, bool)> {
        let mut uses = Vec::new();
        let mut pending = vec![root];
        while let Some(current) = pending.pop() {
            match &self.program.expressions[current].kind {
                ExpressionKind::Name(name)
                | ExpressionKind::SharedAccess(name)
                | ExpressionKind::SharedFieldAccess { name, .. } => {
                    uses.push((name.as_str(), false));
                }
                ExpressionKind::MutableAccess(name)
                | ExpressionKind::MutableFieldAccess { name, .. } => {
                    uses.push((name.as_str(), true));
                }
                ExpressionKind::FieldAccess { object, .. } => pending.push(*object),
                ExpressionKind::IndexAccess { array, index } => {
                    pending.push(*array);
                    pending.push(*index);
                }
                ExpressionKind::Negate(child)
                | ExpressionKind::ArrayRepeat { value: child, .. } => {
                    pending.push(*child);
                }
                ExpressionKind::Binary { left, right, .. } => {
                    pending.push(*left);
                    pending.push(*right);
                }
                ExpressionKind::Call { arguments, .. }
                | ExpressionKind::ArrayLiteral(arguments) => {
                    pending.extend(arguments.iter().copied());
                }
                _ => {}
            }
        }
        uses
    }
}

// ====== has_borrow_conflict ====== //
fn has_borrow_conflict(earlier: &[(&str, bool)], later: &[(&str, bool)]) -> bool {
    earlier.iter().any(|&(first_name, first_exclusive)| {
        later.iter().any(|&(second_name, second_exclusive)| {
            first_name == second_name && (first_exclusive || second_exclusive)
        })
    })
}
