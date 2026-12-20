use crate::diagnostics::Span;
use crate::intermediate_representation::IntermediateProgram;

#[derive(Clone, Copy)]
pub(super) enum Task {
    Evaluate(usize),
    Binary(usize),
    Logical(usize),
    Negate(usize),
    LogicalNot(usize),
    BitwiseNot(usize),
    Call(usize),
    Instruction(usize),
    Declare(usize),
    Store(usize),
    StoreField(usize),
    StorePath(usize),
    Construct(usize),
    ConstructArray(usize),
    RepeatArray(usize),
    LoadIndex(usize),
    LoadFieldOf(usize),
    Branch(usize),
    LoopCheck(usize),
    LoopDecision(usize),
    LoopStep(usize),
    ReturnValue(usize),
    LeaveScope,
    CompleteFunction,
    StartMain,
    CompleteProgram,
    DiscardValue,
}

impl Task {
    // ====== read_span ====== //
    pub fn read_span(self, program: &IntermediateProgram) -> Option<Span> {
        match self {
            Self::Evaluate(identifier)
            | Self::Binary(identifier)
            | Self::Logical(identifier)
            | Self::Negate(identifier)
            | Self::LogicalNot(identifier)
            | Self::BitwiseNot(identifier)
            | Self::Construct(identifier)
            | Self::ConstructArray(identifier)
            | Self::RepeatArray(identifier)
            | Self::LoadIndex(identifier)
            | Self::LoadFieldOf(identifier)
            | Self::Call(identifier) => Some(program.expressions[identifier].span),
            Self::Instruction(identifier)
            | Self::Declare(identifier)
            | Self::Store(identifier)
            | Self::StoreField(identifier)
            | Self::StorePath(identifier)
            | Self::Branch(identifier)
            | Self::LoopCheck(identifier)
            | Self::LoopDecision(identifier)
            | Self::LoopStep(identifier)
            | Self::ReturnValue(identifier) => Some(program.instructions[identifier].span),
            _ => None,
        }
    }
}
