use super::{BindingId, ExpressionId, InstructionId};
use crate::diagnostics::Span;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PathStep {
    Field(usize),
    Index(ExpressionId),
}

#[derive(Debug, PartialEq, Eq)]
pub struct Instruction {
    pub kind: InstructionKind,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub enum InstructionKind {
    Declare {
        binding: BindingId,
        initializer: ExpressionId,
    },
    Store {
        binding: BindingId,
        value: ExpressionId,
    },
    StoreField {
        binding: BindingId,
        path: Vec<usize>,
        value: ExpressionId,
    },
    StorePath {
        binding: BindingId,
        path: Vec<PathStep>,
        value: ExpressionId,
    },
    CheckedIncrement(BindingId),
    Evaluate(ExpressionId),
    Return(Option<ExpressionId>),
    Break(InstructionId),
    Continue(InstructionId),
    Block(Vec<InstructionId>),
    If {
        condition: ExpressionId,
        then_block: InstructionId,
        else_branch: Option<InstructionId>,
    },
    While {
        condition: ExpressionId,
        body: InstructionId,
    },
    For {
        initializer: InstructionId,
        condition: ExpressionId,
        update: InstructionId,
        body: InstructionId,
    },
}
