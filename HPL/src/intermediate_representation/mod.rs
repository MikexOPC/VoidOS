pub mod control_flow;
mod dump;
mod expression;
mod instruction;
mod lowering;
pub(crate) use lowering::lower_analysis;
mod program;
mod types;
pub use dump::write_intermediate_program;
pub use expression::{CallTarget, Constant, Expression, ExpressionKind};
pub use instruction::{Instruction, InstructionKind, PathStep};
pub use lowering::{LoweringLimits, LoweringReport, lower_source};
pub use program::{
    AccessMode, Binding, BindingId, BindingOwner, ExpressionId, FieldDefinition, Function,
    FunctionId, InstructionId, IntermediateProgram, StructDefinition, StructId,
};
pub use types::{ArrayElementType, BinaryOperator, BuiltinFunction, PrimitiveType};
