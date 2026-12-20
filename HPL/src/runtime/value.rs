use super::array::ArrayStorage;
use super::buffer::BufferStorage;
use super::structure::StructStorage;
use super::text::{TextBudget, TextStorage};
use crate::diagnostics::RuntimeError;
use crate::integer_kind::{FloatKind, IntegerKind};
use crate::intermediate_representation::{BinaryOperator, BuiltinFunction};
use std::rc::Rc;

#[derive(Clone, Debug, PartialEq, Eq)]
pub(super) enum Value {
    Integer(i128),
    Float32(u32),
    Float64(u64),
    Char(char),
    Boolean(bool),
    Text(Rc<TextStorage>),
    Buffer(Rc<BufferStorage>),
    Struct(Rc<StructStorage>),
    Array(Rc<ArrayStorage>),
    List(Rc<ArrayStorage>),
    Void,
}

// ====== convert_float_to_integer ====== //
pub(super) fn convert_float_to_integer(value: f64, kind: IntegerKind) -> Option<i128> {
    if !value.is_finite() {
        return None;
    }
    let truncated = value.trunc();
    let in_range = match kind {
        IntegerKind::I64 => {
            (-9_223_372_036_854_775_808.0_f64..9_223_372_036_854_775_808.0_f64).contains(&truncated)
        }
        IntegerKind::U64 => (0.0..18_446_744_073_709_551_616.0_f64).contains(&truncated),
        _ => (kind.read_minimum() as f64..=kind.read_maximum() as f64).contains(&truncated),
    };
    if !in_range {
        return None;
    }
    let integer = truncated as i128;
    kind.contains(integer).then_some(integer)
}

// ====== convert_value_to_float ====== //
pub(super) fn convert_value_to_float(value: &Value, kind: FloatKind) -> Option<Value> {
    let as_f64 = match value {
        Value::Integer(number) => *number as f64,
        Value::Float32(bits) => f64::from(f32::from_bits(*bits)),
        Value::Float64(bits) => f64::from_bits(*bits),
        _ => return None,
    };
    match kind {
        FloatKind::F32 => Some(Value::Float32((as_f64 as f32).to_bits())),
        FloatKind::F64 => Some(Value::Float64(as_f64.to_bits())),
    }
}

// ====== calculate_float_binary ====== //
pub(super) fn calculate_float_binary(
    operator: BinaryOperator,
    left: &Value,
    right: &Value,
) -> Option<Value> {
    match (left, right) {
        (Value::Float32(left_bits), Value::Float32(right_bits)) => {
            let a = f32::from_bits(*left_bits);
            let b = f32::from_bits(*right_bits);
            let result = match operator {
                BinaryOperator::CheckedAdd => a + b,
                BinaryOperator::CheckedSubtract => a - b,
                BinaryOperator::CheckedMultiply => a * b,
                BinaryOperator::CheckedDivide => a / b,
                _ => return None,
            };
            Some(Value::Float32(result.to_bits()))
        }
        (Value::Float64(left_bits), Value::Float64(right_bits)) => {
            let a = f64::from_bits(*left_bits);
            let b = f64::from_bits(*right_bits);
            let result = match operator {
                BinaryOperator::CheckedAdd => a + b,
                BinaryOperator::CheckedSubtract => a - b,
                BinaryOperator::CheckedMultiply => a * b,
                BinaryOperator::CheckedDivide => a / b,
                _ => return None,
            };
            Some(Value::Float64(result.to_bits()))
        }
        _ => None,
    }
}

// ====== negate_float_value ====== //
pub(super) fn negate_float_value(value: &Value) -> Option<Value> {
    match value {
        Value::Float32(bits) => Some(Value::Float32((-f32::from_bits(*bits)).to_bits())),
        Value::Float64(bits) => Some(Value::Float64((-f64::from_bits(*bits)).to_bits())),
        _ => None,
    }
}

// ====== compare_runtime_values ====== //
pub(super) fn compare_runtime_values(
    operator: BinaryOperator,
    left: &Value,
    right: &Value,
) -> Option<bool> {
    match (left, right) {
        (Value::Float32(a), Value::Float32(b)) => compare_f64(
            operator,
            f64::from(f32::from_bits(*a)),
            f64::from(f32::from_bits(*b)),
        ),
        (Value::Float64(a), Value::Float64(b)) => {
            compare_f64(operator, f64::from_bits(*a), f64::from_bits(*b))
        }
        (Value::Char(a), Value::Char(b)) => compare_ordered(operator, a, b),
        (Value::Integer(a), Value::Integer(b)) => compare_ordered(operator, a, b),
        _ => match operator {
            BinaryOperator::Equal => Some(left == right),
            BinaryOperator::NotEqual => Some(left != right),
            _ => None,
        },
    }
}

// ====== compare_f64 ====== //
fn compare_f64(operator: BinaryOperator, left: f64, right: f64) -> Option<bool> {
    match operator {
        BinaryOperator::Equal => Some(left == right),
        BinaryOperator::NotEqual => Some(left != right),
        BinaryOperator::Less => Some(left < right),
        BinaryOperator::LessOrEqual => Some(left <= right),
        BinaryOperator::Greater => Some(left > right),
        BinaryOperator::GreaterOrEqual => Some(left >= right),
        _ => None,
    }
}

// ====== compare_ordered ====== //
fn compare_ordered<T: Ord>(operator: BinaryOperator, left: &T, right: &T) -> Option<bool> {
    match operator {
        BinaryOperator::Equal => Some(left == right),
        BinaryOperator::NotEqual => Some(left != right),
        BinaryOperator::Less => Some(left < right),
        BinaryOperator::LessOrEqual => Some(left <= right),
        BinaryOperator::Greater => Some(left > right),
        BinaryOperator::GreaterOrEqual => Some(left >= right),
        _ => None,
    }
}

// ====== bitwise_not_integer ====== //
pub(super) fn bitwise_not_integer(value: i128, kind: IntegerKind) -> i128 {
    match kind {
        IntegerKind::I8 => i128::from(!(value as i8)),
        IntegerKind::U8 => i128::from(!(value as u8)),
        IntegerKind::I16 => i128::from(!(value as i16)),
        IntegerKind::U16 => i128::from(!(value as u16)),
        IntegerKind::I32 => i128::from(!(value as i32)),
        IntegerKind::U32 => i128::from(!(value as u32)),
        IntegerKind::I64 => i128::from(!(value as i64)),
        IntegerKind::U64 => i128::from(!(value as u64)),
    }
}

// ====== calculate_bitwise_or_shift ====== //
pub(super) fn calculate_bitwise_or_shift(
    operator: BinaryOperator,
    left: i128,
    right: i128,
    kind: IntegerKind,
) -> Result<i128, RuntimeError> {
    match operator {
        BinaryOperator::CheckedRemainder => {
            if right == 0 {
                return Err(RuntimeError::DivisionByZero);
            }
            if kind.is_signed() && left == kind.read_minimum() && right == -1 {
                return Err(RuntimeError::Overflow);
            }
            Ok(left % right)
        }
        BinaryOperator::BitwiseAnd => Ok(mask_integer(left & right, kind)),
        BinaryOperator::BitwiseXor => Ok(mask_integer(left ^ right, kind)),
        BinaryOperator::BitwiseOr => Ok(mask_integer(left | right, kind)),
        BinaryOperator::CheckedShiftLeft => shift_left_checked(left, right, kind),
        BinaryOperator::CheckedShiftRight => shift_right_checked(left, right, kind),
        _ => Err(RuntimeError::Unsupported),
    }
}

// ====== mask_integer ====== //
fn mask_integer(value: i128, kind: IntegerKind) -> i128 {
    match kind {
        IntegerKind::I8 => i128::from(value as i8),
        IntegerKind::U8 => i128::from(value as u8),
        IntegerKind::I16 => i128::from(value as i16),
        IntegerKind::U16 => i128::from(value as u16),
        IntegerKind::I32 => i128::from(value as i32),
        IntegerKind::U32 => i128::from(value as u32),
        IntegerKind::I64 => i128::from(value as i64),
        IntegerKind::U64 => i128::from(value as u64),
    }
}

// ====== kind_bit_width ====== //
fn kind_bit_width(kind: IntegerKind) -> u32 {
    match kind {
        IntegerKind::I8 | IntegerKind::U8 => 8,
        IntegerKind::I16 | IntegerKind::U16 => 16,
        IntegerKind::I32 | IntegerKind::U32 => 32,
        IntegerKind::I64 | IntegerKind::U64 => 64,
    }
}

// ====== shift_left_checked ====== //
fn shift_left_checked(left: i128, right: i128, kind: IntegerKind) -> Result<i128, RuntimeError> {
    let bits = i128::from(kind_bit_width(kind));
    if right < 0 || right >= bits {
        return Err(RuntimeError::Overflow);
    }
    let shift = right as u32;
    Ok(match kind {
        IntegerKind::I8 => i128::from((left as i8).wrapping_shl(shift)),
        IntegerKind::U8 => i128::from((left as u8).wrapping_shl(shift)),
        IntegerKind::I16 => i128::from((left as i16).wrapping_shl(shift)),
        IntegerKind::U16 => i128::from((left as u16).wrapping_shl(shift)),
        IntegerKind::I32 => i128::from((left as i32).wrapping_shl(shift)),
        IntegerKind::U32 => i128::from((left as u32).wrapping_shl(shift)),
        IntegerKind::I64 => i128::from((left as i64).wrapping_shl(shift)),
        IntegerKind::U64 => i128::from((left as u64).wrapping_shl(shift)),
    })
}

// ====== shift_right_checked ====== //
fn shift_right_checked(left: i128, right: i128, kind: IntegerKind) -> Result<i128, RuntimeError> {
    let bits = i128::from(kind_bit_width(kind));
    if right < 0 || right >= bits {
        return Err(RuntimeError::Overflow);
    }
    let shift = right as u32;
    Ok(match kind {
        IntegerKind::I8 => i128::from((left as i8).wrapping_shr(shift)),
        IntegerKind::U8 => i128::from((left as u8).wrapping_shr(shift)),
        IntegerKind::I16 => i128::from((left as i16).wrapping_shr(shift)),
        IntegerKind::U16 => i128::from((left as u16).wrapping_shr(shift)),
        IntegerKind::I32 => i128::from((left as i32).wrapping_shr(shift)),
        IntegerKind::U32 => i128::from((left as u32).wrapping_shr(shift)),
        IntegerKind::I64 => i128::from((left as i64).wrapping_shr(shift)),
        IntegerKind::U64 => i128::from((left as u64).wrapping_shr(shift)),
    })
}

// ====== execute_std_string_builtin ====== //
pub(super) fn execute_std_string_builtin(
    builtin: BuiltinFunction,
    arguments: &[Value],
    text_budget: &TextBudget,
    maximum_text_bytes: usize,
) -> Result<Value, RuntimeError> {
    match (builtin, arguments) {
        (BuiltinFunction::StrLen, [Value::Text(storage)]) => {
            let len = i32::try_from(storage.text.len()).map_err(|_| RuntimeError::Overflow)?;
            Ok(Value::Integer(i128::from(len)))
        }
        (BuiltinFunction::StrByteAt, [Value::Text(storage), Value::Integer(index)]) => {
            let pos = usize::try_from(*index).map_err(|_| RuntimeError::ArrayIndex)?;
            let byte = storage
                .text
                .as_bytes()
                .get(pos)
                .copied()
                .ok_or(RuntimeError::ArrayIndex)?;
            Ok(Value::Integer(i128::from(byte)))
        }
        (
            BuiltinFunction::StrSlice,
            [
                Value::Text(storage),
                Value::Integer(start),
                Value::Integer(end),
            ],
        ) => {
            let s = usize::try_from(*start).map_err(|_| RuntimeError::ArrayIndex)?;
            let e = usize::try_from(*end).map_err(|_| RuntimeError::ArrayIndex)?;
            let slice = storage.text.get(s..e).ok_or(RuntimeError::ArrayIndex)?;
            let stored = text_budget
                .store_text(slice.to_owned(), maximum_text_bytes)
                .ok_or(RuntimeError::ResourceLimit)?;
            Ok(Value::Text(stored))
        }
        (BuiltinFunction::StrConcat, [Value::Text(left), Value::Text(right)]) => {
            let mut combined = String::with_capacity(left.text.len() + right.text.len());
            combined.push_str(&left.text);
            combined.push_str(&right.text);
            let stored = text_budget
                .store_text(combined, maximum_text_bytes)
                .ok_or(RuntimeError::ResourceLimit)?;
            Ok(Value::Text(stored))
        }
        (BuiltinFunction::IntToStr, [Value::Integer(value)]) => {
            let stored = text_budget
                .store_text(value.to_string(), maximum_text_bytes)
                .ok_or(RuntimeError::ResourceLimit)?;
            Ok(Value::Text(stored))
        }
        (BuiltinFunction::ArgCount, []) => Ok(Value::Integer(0)),
        _ => Err(RuntimeError::Unsupported),
    }
}
