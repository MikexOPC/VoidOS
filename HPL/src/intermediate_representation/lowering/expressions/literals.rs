use super::super::{LoweringResult, create_error};
use crate::diagnostics::{LoweringError, Span};
use crate::integer_kind::parse_integer_literal;

// ====== read_integer ====== //
pub(super) fn read_integer(text: &str, span: Span) -> LoweringResult<i128> {
    parse_integer_literal(text)
        .and_then(|value| i128::try_from(value).ok())
        .ok_or_else(|| create_error(LoweringError::Unsupported, span))
}

// ====== read_negative_integer ====== //
pub(super) fn read_negative_integer(text: &str, span: Span) -> LoweringResult<i128> {
    read_integer(text, span).map(|magnitude| -magnitude)
}
