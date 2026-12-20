use crate::diagnostics::IntegerTextError;
use crate::integer_kind::IntegerKind;

// ====== parse_integer_text ====== //
pub fn parse_integer_text(text: &str, kind: IntegerKind) -> Result<i128, IntegerTextError> {
    validate_decimal_text(text)?;
    text.parse::<i128>()
        .ok()
        .filter(|&value| kind.contains(value))
        .ok_or(IntegerTextError::OutOfRange)
}

// ====== validate_decimal_text ====== //
fn validate_decimal_text(text: &str) -> Result<(), IntegerTextError> {
    let digits = match text.as_bytes() {
        [b'+' | b'-', digits @ ..] => digits,
        digits => digits,
    };
    if digits.is_empty() || !digits.iter().all(u8::is_ascii_digit) {
        return Err(IntegerTextError::InvalidFormat);
    }
    Ok(())
}
