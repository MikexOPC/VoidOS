use crate::abstract_syntax_tree::{ExpressionId, Program, StatementId};
use crate::diagnostics::Span;

#[derive(Clone, Copy)]
pub(super) enum Task {
    Evaluate(ExpressionId),
    Binary(ExpressionId),
    Logical(ExpressionId),
    Negate(ExpressionId),
    Call(ExpressionId),
    Statement(StatementId),
    Declare(StatementId),
    Assign(StatementId),
    Branch(StatementId),
    LoopCheck(StatementId),
    LoopDecision(StatementId),
    LoopStep(StatementId),
    LeaveScope,
    ReturnValue(StatementId),
    CompleteFunction,
    StartMain,
    CompleteProgram,
    DiscardValue,
}

impl Task {
    // ====== read_span ====== //
    pub fn read_span(self, program: &Program) -> Option<Span> {
        match self {
            Self::Evaluate(identifier)
            | Self::Binary(identifier)
            | Self::Logical(identifier)
            | Self::Negate(identifier)
            | Self::Call(identifier) => Some(program.expressions[identifier].span),
            Self::Statement(identifier)
            | Self::Declare(identifier)
            | Self::Assign(identifier)
            | Self::Branch(identifier)
            | Self::LoopCheck(identifier)
            | Self::LoopDecision(identifier)
            | Self::LoopStep(identifier)
            | Self::ReturnValue(identifier) => Some(program.statements[identifier].span),
            _ => None,
        }
    }
}
