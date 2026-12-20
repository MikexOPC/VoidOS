mod calls;
mod conversions;
mod hints;
mod literals;
mod operators;
mod references;
mod statements;
use super::expression_type::ExpressionType;

#[derive(Clone, Copy)]
pub(super) struct TypeContext {
    pub expected: ExpressionType,
    pub is_negative_literal: bool,
}

impl TypeContext {
    // ====== for_type ====== //
    pub fn for_type(expected: ExpressionType) -> Self {
        Self {
            expected,
            is_negative_literal: false,
        }
    }
}
