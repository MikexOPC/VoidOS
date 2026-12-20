use super::{Expression, Instruction, PrimitiveType};
use crate::diagnostics::Span;

pub type ExpressionId = usize;
pub type InstructionId = usize;
pub type BindingId = usize;
pub type FunctionId = usize;
pub type StructId = usize;

#[derive(Debug, Default, PartialEq, Eq)]
pub struct IntermediateProgram {
    pub expressions: Vec<Expression>,
    pub instructions: Vec<Instruction>,
    pub bindings: Vec<Binding>,
    pub structs: Vec<StructDefinition>,
    pub functions: Vec<Function>,
    pub global_variables: Vec<InstructionId>,
}

#[derive(Debug, PartialEq, Eq)]
pub struct FieldDefinition {
    pub name: String,
    pub value_type: PrimitiveType,
}

#[derive(Debug, PartialEq, Eq)]
pub struct StructDefinition {
    pub name: String,
    pub fields: Vec<FieldDefinition>,
    pub is_copyable: bool,
    pub span: Span,
}

impl IntermediateProgram {
    // ====== is_move_type ====== //
    pub fn is_move_type(&self, value_type: PrimitiveType) -> bool {
        match value_type {
            PrimitiveType::Buffer | PrimitiveType::List(_) => true,
            PrimitiveType::Struct(identifier) => !self.structs[identifier].is_copyable,
            _ => false,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AccessMode {
    Owned,
    Shared,
    Exclusive,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum BindingOwner {
    Global,
    Parameter(FunctionId),
    Local(FunctionId),
}

#[derive(Debug, PartialEq, Eq)]
pub struct Binding {
    pub name: String,
    pub value_type: PrimitiveType,
    pub is_constant: bool,
    pub access: AccessMode,
    pub owner: BindingOwner,
    pub span: Span,
}

#[derive(Debug, PartialEq, Eq)]
pub struct Function {
    pub name: String,
    pub parameters: Vec<BindingId>,
    pub result_type: PrimitiveType,
    pub body: InstructionId,
    pub is_entry_point: bool,
    pub span: Span,
}
