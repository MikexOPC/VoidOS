mod expression;
mod statement;
use crate::diagnostics::Span;
pub use expression::{Expression, ExpressionKind};
pub use statement::{
    AssignStep, Statement, StatementKind, VariableDeclaration, WhenArm, WhenPattern,
};

pub type ExpressionId = usize;
pub type StatementId = usize;

#[derive(Debug, Default, PartialEq, Eq)]
pub struct Program {
    pub imports: Vec<Import>,
    pub expressions: Vec<Expression>,
    pub statements: Vec<Statement>,
    pub functions: Vec<Function>,
    pub structs: Vec<StructDeclaration>,
    pub enums: Vec<EnumDeclaration>,
    pub global_variables: Vec<StatementId>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ParameterAccess {
    Value,
    Shared,
    Exclusive,
}

#[derive(Debug, PartialEq, Eq)]
pub struct Parameter {
    pub name: String,
    pub declared_type: String,
    pub access: ParameterAccess,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub struct Field {
    pub name: String,
    pub declared_type: String,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub struct StructDeclaration {
    pub is_public: bool,
    pub name: String,
    pub fields: Vec<Field>,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub struct EnumVariant {
    pub name: String,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub struct EnumDeclaration {
    pub is_public: bool,
    pub name: String,
    pub variants: Vec<EnumVariant>,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub struct Function {
    pub is_public: bool,
    pub is_entry_point: bool,
    pub name: String,
    pub parameters: Vec<Parameter>,
    pub return_type: String,
    pub body: StatementId,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub struct Import {
    pub path: String,
    pub span: Span,
}
