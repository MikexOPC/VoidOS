use super::flow::{Flow, classify_flow};
use crate::abstract_syntax_tree::{Program, StatementId, StatementKind};

enum Work {
    Read(StatementId),
    Finish(StatementId),
}

// ====== analyze_body ====== //
pub(super) fn analyze_body(program: &Program, body: StatementId, flows: &mut [Flow]) {
    let mut pending = vec![Work::Read(body)];
    while let Some(work) = pending.pop() {
        match work {
            Work::Read(identifier) => {
                pending.push(Work::Finish(identifier));
                push_children(&program.statements[identifier].kind, &mut pending);
            }
            Work::Finish(identifier) => {
                flows[identifier] =
                    classify_flow(program, &program.statements[identifier].kind, flows);
            }
        }
    }
}

// ====== push_children ====== //
fn push_children(kind: &StatementKind, pending: &mut Vec<Work>) {
    match kind {
        StatementKind::Block(children) => {
            pending.extend(children.iter().rev().map(|&child| Work::Read(child)));
        }
        StatementKind::If {
            then_block,
            else_branch,
            ..
        } => {
            if let Some(branch) = else_branch {
                pending.push(Work::Read(*branch));
            }
            pending.push(Work::Read(*then_block));
        }
        StatementKind::While { body, .. } | StatementKind::For { body, .. } => {
            pending.push(Work::Read(*body));
        }
        StatementKind::When { arms, .. } => {
            for arm in arms.iter().rev() {
                pending.push(Work::Read(arm.body));
            }
        }
        _ => {}
    }
}
