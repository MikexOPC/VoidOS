use crate::abstract_syntax_tree::{
    ExpressionId, ExpressionKind, Program, StatementId, StatementKind,
};

#[derive(Clone, Copy, Default)]
pub(super) struct Flow {
    pub can_complete: bool,
    pub can_break: bool,
}

const NORMAL_FLOW: Flow = Flow {
    can_complete: true,
    can_break: false,
};

// ====== classify_flow ====== //
pub(super) fn classify_flow(program: &Program, kind: &StatementKind, flows: &[Flow]) -> Flow {
    match kind {
        StatementKind::Return(_) | StatementKind::Continue => Flow::default(),
        StatementKind::Break => Flow {
            can_complete: false,
            can_break: true,
        },
        StatementKind::Block(children) => classify_block(children, flows),
        StatementKind::If {
            condition,
            then_block,
            else_branch,
        } => classify_conditional(
            read_condition(program, *condition),
            flows[*then_block],
            else_branch.map_or(NORMAL_FLOW, |branch| flows[branch]),
        ),
        StatementKind::While { condition, body }
        | StatementKind::For {
            condition, body, ..
        } => Flow {
            can_complete: read_condition(program, *condition) != Some(true)
                || flows[*body].can_break,
            can_break: false,
        },
        StatementKind::When { arms, .. } => Flow {
            can_complete: arms.iter().any(|arm| flows[arm.body].can_complete),
            can_break: arms.iter().any(|arm| flows[arm.body].can_break),
        },
        _ => NORMAL_FLOW,
    }
}

// ====== classify_conditional ====== //
fn classify_conditional(condition: Option<bool>, then_flow: Flow, else_flow: Flow) -> Flow {
    match condition {
        Some(true) => then_flow,
        Some(false) => else_flow,
        None => Flow {
            can_complete: then_flow.can_complete || else_flow.can_complete,
            can_break: then_flow.can_break || else_flow.can_break,
        },
    }
}

// ====== classify_block ====== //
fn classify_block(children: &[StatementId], flows: &[Flow]) -> Flow {
    let mut block_flow = NORMAL_FLOW;
    for &child in children {
        if !block_flow.can_complete {
            break;
        }
        block_flow.can_break |= flows[child].can_break;
        block_flow.can_complete = flows[child].can_complete;
    }
    block_flow
}

// ====== read_condition ====== //
fn read_condition(program: &Program, condition: ExpressionId) -> Option<bool> {
    match program.expressions[condition].kind {
        ExpressionKind::Boolean(value) => Some(value),
        _ => None,
    }
}
