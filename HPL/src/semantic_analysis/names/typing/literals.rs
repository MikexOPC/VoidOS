use super::super::expression_type::ExpressionType;
use super::{super::Resolver, TypeContext};
use crate::diagnostics::{SemanticError, Span};
use crate::integer_kind::{DEFAULT_INTEGER_KIND, FloatKind, IntegerKind, parse_integer_literal};

impl Resolver<'_, '_> {
    // ====== classify_integer_literal ====== //
    pub fn classify_integer_literal(
        &mut self,
        text: &str,
        context: TypeContext,
        span: Span,
    ) -> ExpressionType {
        let kind = context
            .expected
            .read_integer_kind()
            .unwrap_or(DEFAULT_INTEGER_KIND);
        if parse_integer_literal(text)
            .is_some_and(|magnitude| magnitude <= read_magnitude_limit(kind, context))
        {
            return ExpressionType::Integer(kind);
        }
        self.report_error(SemanticError::IntegerLiteralRange, span);
        ExpressionType::Unresolved
    }

    // ====== classify_float_literal ====== //
    pub fn classify_float_literal(
        &mut self,
        text: &str,
        context: TypeContext,
        span: Span,
    ) -> ExpressionType {
        let kind = context.expected.read_float_kind().unwrap_or(FloatKind::F64);
        let is_valid = match kind {
            FloatKind::F32 => text.parse::<f32>().is_ok_and(|value| value.is_finite()),
            FloatKind::F64 => text.parse::<f64>().is_ok_and(|value| value.is_finite()),
        };
        if is_valid {
            return ExpressionType::Float(kind);
        }
        self.report_error(SemanticError::IntegerLiteralRange, span);
        ExpressionType::Unresolved
    }
}

// ====== read_magnitude_limit ====== //
fn read_magnitude_limit(kind: IntegerKind, context: TypeContext) -> u128 {
    if context.is_negative_literal {
        kind.read_minimum().unsigned_abs()
    } else {
        kind.read_maximum().unsigned_abs()
    }
}
