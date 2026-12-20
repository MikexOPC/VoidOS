use crate::diagnostics::{CodegenError, Diagnostic, ErrorKind, Span};
use crate::integer_kind::{FloatKind, IntegerKind};
use crate::intermediate_representation::PrimitiveType;

// ====== create_error ====== //
pub(super) fn create_error(error: CodegenError, span: Span) -> Diagnostic {
    Diagnostic::new(ErrorKind::Codegen(error), span)
}

// ====== read_llvm_type ====== //
pub(super) fn read_llvm_type(value_type: PrimitiveType, _span: Span) -> Result<String, Diagnostic> {
    match value_type {
        PrimitiveType::Boolean => Ok("i1".to_owned()),
        PrimitiveType::Integer(kind) => Ok(read_integer_llvm_type(kind).to_owned()),
        PrimitiveType::Float(kind) => Ok(read_float_llvm_type(kind).to_owned()),
        PrimitiveType::Char => Ok("i32".to_owned()),
        PrimitiveType::String => Ok("%hpl.string".to_owned()),
        PrimitiveType::Buffer => Ok("%hpl.buffer".to_owned()),
        PrimitiveType::List(_) => Ok("%hpl.list".to_owned()),
        PrimitiveType::Struct(identifier) => Ok(format!("%hpl.struct.{identifier}")),
        PrimitiveType::Array { element, length } => {
            let elem_type = read_llvm_type(element.to_primitive_type(), _span)?;
            Ok(format!("[{length} x {elem_type}]"))
        }
        PrimitiveType::Void => Ok("void".to_owned()),
    }
}

// ====== read_integer_llvm_type ====== //
pub(super) fn read_integer_llvm_type(kind: IntegerKind) -> &'static str {
    match kind {
        IntegerKind::I8 | IntegerKind::U8 => "i8",
        IntegerKind::I16 | IntegerKind::U16 => "i16",
        IntegerKind::I32 | IntegerKind::U32 => "i32",
        IntegerKind::I64 | IntegerKind::U64 => "i64",
    }
}

// ====== read_float_llvm_type ====== //
pub(super) fn read_float_llvm_type(kind: FloatKind) -> &'static str {
    match kind {
        FloatKind::F32 => "float",
        FloatKind::F64 => "double",
    }
}

// ====== read_integer_bits ====== //
pub(super) fn read_integer_bits(kind: IntegerKind) -> u32 {
    match kind {
        IntegerKind::I8 | IntegerKind::U8 => 8,
        IntegerKind::I16 | IntegerKind::U16 => 16,
        IntegerKind::I32 | IntegerKind::U32 => 32,
        IntegerKind::I64 | IntegerKind::U64 => 64,
    }
}

// ====== read_zero_literal ====== //
pub(super) fn read_zero_literal(
    value_type: PrimitiveType,
    span: Span,
) -> Result<&'static str, Diagnostic> {
    match value_type {
        PrimitiveType::Boolean => Ok("false"),
        PrimitiveType::Integer(_) | PrimitiveType::Char => Ok("0"),
        PrimitiveType::Float(_) => Ok("0.0"),
        PrimitiveType::String
        | PrimitiveType::Buffer
        | PrimitiveType::List(_)
        | PrimitiveType::Struct(_)
        | PrimitiveType::Array { .. } => Ok("zeroinitializer"),
        _ => Err(create_error(CodegenError::Unsupported, span)),
    }
}

// ====== read_overflow_intrinsic ====== //
pub(super) fn read_overflow_intrinsic(operation: &str, kind: IntegerKind) -> String {
    let prefix = if kind.is_signed() { "s" } else { "u" };
    let llvm_type = read_integer_llvm_type(kind);
    format!("llvm.{prefix}{operation}.with.overflow.{llvm_type}")
}

// ====== format_llvm_string_bytes ====== //
pub(super) fn format_llvm_string_bytes(text: &str) -> (usize, String) {
    let bytes = text.as_bytes();
    let mut encoded = String::with_capacity(bytes.len() + 8);
    for &byte in bytes {
        if (0x20..=0x7E).contains(&byte) && byte != b'"' && byte != b'\\' {
            encoded.push(byte as char);
        } else {
            encoded.push_str(&format!("\\{byte:02X}"));
        }
    }
    encoded.push_str("\\00");
    (bytes.len() + 1, encoded)
}
