use crate::abstract_syntax_tree::{Function, Program, StatementId, StatementKind};
use crate::diagnostics::{Diagnostic, ErrorKind, SemanticError};

// ====== check_function_body ====== //
pub(crate) fn check_function_body(
    program: &Program,
    function: &Function,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) {
    let mut pending = vec![(function.body, 0_usize)];
    while let Some((identifier, loop_depth)) = pending.pop() {
        if diagnostics.len() >= maximum_errors {
            break;
        }
        let statement = &program.statements[identifier];
        let error = check_statement_context(&statement.kind, function, loop_depth);
        if let Some(error) = error {
            diagnostics.push(Diagnostic::new(ErrorKind::Semantic(error), statement.span));
        }
        push_children(&statement.kind, loop_depth, &mut pending);
    }
}

// ====== check_statement_context ====== //
fn check_statement_context(
    kind: &StatementKind,
    function: &Function,
    loop_depth: usize,
) -> Option<SemanticError> {
    match kind {
        StatementKind::Break if loop_depth == 0 => Some(SemanticError::BreakOutsideLoop),
        StatementKind::Continue if loop_depth == 0 => Some(SemanticError::ContinueOutsideLoop),
        StatementKind::Return(_) if function.is_entry_point => None,
        StatementKind::Return(Some(_)) if function.return_type == "void" => {
            Some(SemanticError::ValueInVoidReturn)
        }
        StatementKind::Return(None) if function.return_type != "void" => {
            Some(SemanticError::MissingReturnValue)
        }
        _ => None,
    }
}

// ====== push_children ====== //
fn push_children(kind: &StatementKind, loop_depth: usize, pending: &mut Vec<(StatementId, usize)>) {
    match kind {
        StatementKind::Block(children) => {
            pending.extend(children.iter().rev().map(|&child| (child, loop_depth)))
        }
        StatementKind::If {
            then_block,
            else_branch,
            ..
        } => {
            if let Some(branch) = else_branch {
                pending.push((*branch, loop_depth));
            }
            pending.push((*then_block, loop_depth));
        }
        StatementKind::While { body, .. } | StatementKind::For { body, .. } => {
            pending.push((*body, loop_depth + 1))
        }
        StatementKind::When { arms, .. } => {
            for arm in arms.iter().rev() {
                pending.push((arm.body, loop_depth));
            }
        }
        _ => {}
    }
}
