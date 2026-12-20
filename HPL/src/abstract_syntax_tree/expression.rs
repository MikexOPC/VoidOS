use super::ExpressionId;
use crate::diagnostics::Span;

#[derive(Debug, PartialEq, Eq)]
pub struct Expression {
    pub kind: ExpressionKind,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub enum ExpressionKind {
    Integer(String),
    Float(String),
    Char(String),
    Boolean(bool),
    RawString(String),
    Name(String),
    MutableAccess(String),
    SharedAccess(String),
    FieldAccess {
        object: ExpressionId,
        field: String,
    },
    MutableFieldAccess {
        name: String,
        fields: Vec<String>,
    },
    SharedFieldAccess {
        name: String,
        fields: Vec<String>,
    },
    Negate(ExpressionId),
    LogicalNot(ExpressionId),
    BitwiseNot(ExpressionId),
    Binary {
        operator: String,
        left: ExpressionId,
        right: ExpressionId,
    },
    Call {
        name: String,
        arguments: Vec<ExpressionId>,
    },
    ArrayLiteral(Vec<ExpressionId>),
    ArrayRepeat {
        value: ExpressionId,
        count: String,
    },
    IndexAccess {
        array: ExpressionId,
        index: ExpressionId,
    },
}
