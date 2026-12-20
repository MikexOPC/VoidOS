use crate::diagnostics::Span;
use crate::intermediate_representation::{
    BinaryOperator, BindingId, CallTarget, Constant, ExpressionId, PrimitiveType, StructId,
};

pub type BlockId = usize;
pub type TemporaryId = usize;

#[derive(Debug, PartialEq, Eq)]
pub struct Step {
    pub kind: StepKind,
    pub span: Span,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FlowPathStep {
    Field(usize),
    Index(TemporaryId),
}

#[derive(Debug, PartialEq, Eq)]
pub enum StepKind {
    LoadConstant {
        target: TemporaryId,
        value: Constant,
    },
    LoadBinding {
        target: TemporaryId,
        binding: BindingId,
    },
    CheckedNegate {
        target: TemporaryId,
        operand: TemporaryId,
    },
    LogicalNot {
        target: TemporaryId,
        operand: TemporaryId,
    },
    BitwiseNot {
        target: TemporaryId,
        operand: TemporaryId,
    },
    Binary {
        target: TemporaryId,
        operator: BinaryOperator,
        left: TemporaryId,
        right: TemporaryId,
    },
    Call {
        target: TemporaryId,
        callee: CallTarget,
        arguments: Vec<TemporaryId>,
        origin: ExpressionId,
    },
    ReadIntoBinding {
        target: TemporaryId,
        binding: BindingId,
    },
    MoveBinding {
        target: TemporaryId,
        binding: BindingId,
    },
    LoadField {
        target: TemporaryId,
        binding: BindingId,
        path: Vec<usize>,
    },
    BorrowField {
        target: TemporaryId,
        binding: BindingId,
        path: Vec<usize>,
        kind: BorrowKind,
    },
    StoreField {
        binding: BindingId,
        path: Vec<usize>,
        source: TemporaryId,
    },
    Construct {
        target: TemporaryId,
        struct_id: StructId,
        fields: Vec<TemporaryId>,
    },
    ConstructArray {
        target: TemporaryId,
        elements: Vec<TemporaryId>,
    },
    RepeatArray {
        target: TemporaryId,
        value: TemporaryId,
        count: usize,
    },
    LoadIndex {
        target: TemporaryId,
        array: TemporaryId,
        index: TemporaryId,
    },
    LoadFieldOf {
        target: TemporaryId,
        object: TemporaryId,
        field: usize,
    },
    StorePath {
        binding: BindingId,
        path: Vec<FlowPathStep>,
        source: TemporaryId,
    },
    BorrowBinding {
        target: TemporaryId,
        binding: BindingId,
        kind: BorrowKind,
    },
    Discard {
        source: TemporaryId,
    },
    DeclareBinding {
        binding: BindingId,
        source: TemporaryId,
    },
    StoreBinding {
        binding: BindingId,
        source: TemporaryId,
    },
    IncrementBinding {
        binding: BindingId,
    },
    Copy {
        target: TemporaryId,
        source: TemporaryId,
    },
    EnterScope,
    LeaveScope,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum BorrowKind {
    Shared,
    Exclusive,
}

#[derive(Debug, PartialEq, Eq)]
pub struct Terminator {
    pub kind: TerminatorKind,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub enum TerminatorKind {
    Jump(BlockId),
    Branch {
        condition: TemporaryId,
        if_true: BlockId,
        if_false: BlockId,
    },
    Return(Option<TemporaryId>),
    Unreachable,
}

#[derive(Debug, PartialEq, Eq)]
pub struct Block {
    pub steps: Vec<Step>,
    pub terminator: Terminator,
}

#[derive(Debug, PartialEq, Eq)]
pub struct ControlFlowGraph {
    pub temporaries: Vec<PrimitiveType>,
    pub blocks: Vec<Block>,
}

#[derive(Debug, PartialEq, Eq)]
pub struct ControlFlowProgram {
    pub global_initialization: ControlFlowGraph,
    pub functions: Vec<ControlFlowGraph>,
}

pub const ENTRY_BLOCK: BlockId = 0;
