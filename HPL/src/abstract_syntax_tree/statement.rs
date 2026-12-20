use super::{ExpressionId, StatementId};
use crate::diagnostics::Span;

#[derive(Debug, PartialEq, Eq)]
pub struct VariableDeclaration {
    pub name: String,
    pub declared_type: String,
    pub is_constant: bool,
    pub initializer: ExpressionId,
}

#[derive(Debug, PartialEq, Eq)]
pub enum AssignStep {
    Field(String),
    Index(ExpressionId),
}

#[derive(Debug, PartialEq, Eq)]
pub enum WhenPattern {
    Wildcard,
    Variant { enum_name: String, variant: String },
    Integer(String),
    NegativeInteger(String),
}

#[derive(Debug, PartialEq, Eq)]
pub struct WhenArm {
    pub pattern: WhenPattern,
    pub body: StatementId,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub struct Statement {
    pub kind: StatementKind,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub enum StatementKind {
    Variable(VariableDeclaration),
    Assign {
        name: String,
        value: ExpressionId,
    },
    AssignField {
        name: String,
        fields: Vec<String>,
        value: ExpressionId,
    },
    AssignPath {
        name: String,
        steps: Vec<AssignStep>,
        value: ExpressionId,
    },
    Increment(String),
    Call(ExpressionId),
    Return(Option<ExpressionId>),
    Break,
    Continue,
    Block(Vec<StatementId>),
    If {
        condition: ExpressionId,
        then_block: StatementId,
        else_branch: Option<StatementId>,
    },
    While {
        condition: ExpressionId,
        body: StatementId,
    },
    For {
        initializer: StatementId,
        condition: ExpressionId,
        update: StatementId,
        body: StatementId,
    },
    When {
        target: ExpressionId,
        arms: Vec<WhenArm>,
    },
}
