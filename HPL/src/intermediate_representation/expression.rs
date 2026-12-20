use super::program::StructId;
use super::{BinaryOperator, BindingId, BuiltinFunction, ExpressionId, FunctionId, PrimitiveType};
use crate::diagnostics::Span;

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Constant {
    Integer(i128),
    Float(u64),
    Char(char),
    Boolean(bool),
    String(String),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CallTarget {
    Function(FunctionId),
    Builtin(BuiltinFunction),
}

#[derive(Debug, PartialEq, Eq)]
pub struct Expression {
    pub kind: ExpressionKind,
    pub value_type: PrimitiveType,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub enum ExpressionKind {
    Constant(Constant),
    Load(BindingId),
    InputDestination(BindingId),
    SharedBorrow(BindingId),
    ExclusiveBorrow(BindingId),
    LoadField {
        binding: BindingId,
        path: Vec<usize>,
    },
    SharedFieldBorrow {
        binding: BindingId,
        path: Vec<usize>,
    },
    ExclusiveFieldBorrow {
        binding: BindingId,
        path: Vec<usize>,
    },
    Construct {
        struct_id: StructId,
        fields: Vec<ExpressionId>,
    },
    ConstructArray(Vec<ExpressionId>),
    RepeatArray {
        value: ExpressionId,
        count: usize,
    },
    LoadIndex {
        array: ExpressionId,
        index: ExpressionId,
    },
    LoadFieldOf {
        object: ExpressionId,
        field: usize,
    },
    CheckedNegate(ExpressionId),
    LogicalNot(ExpressionId),
    BitwiseNot(ExpressionId),
    Binary {
        operator: BinaryOperator,
        left: ExpressionId,
        right: ExpressionId,
    },
    Call {
        target: CallTarget,
        arguments: Vec<ExpressionId>,
    },
}
