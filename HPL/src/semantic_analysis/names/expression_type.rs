use crate::integer_kind::{FloatKind, IntegerKind};

pub const MAXIMUM_ARRAY_LENGTH: usize = 1024;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct StructId(pub usize);

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct EnumId(pub usize);

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ArrayElementType {
    Boolean,
    String,
    Integer(IntegerKind),
    Float(FloatKind),
    Char,
    Struct(StructId),
    Enum(EnumId),
}

impl ArrayElementType {
    // ====== to_expression_type ====== //
    pub fn to_expression_type(self) -> ExpressionType {
        match self {
            Self::Boolean => ExpressionType::Boolean,
            Self::String => ExpressionType::String,
            Self::Integer(kind) => ExpressionType::Integer(kind),
            Self::Float(kind) => ExpressionType::Float(kind),
            Self::Char => ExpressionType::Char,
            Self::Struct(identifier) => ExpressionType::Struct(identifier),
            Self::Enum(identifier) => ExpressionType::Enum(identifier),
        }
    }

    // ====== from_expression_type ====== //
    pub fn from_expression_type(value_type: ExpressionType) -> Option<Self> {
        match value_type {
            ExpressionType::Boolean => Some(Self::Boolean),
            ExpressionType::String => Some(Self::String),
            ExpressionType::Integer(kind) => Some(Self::Integer(kind)),
            ExpressionType::Float(kind) => Some(Self::Float(kind)),
            ExpressionType::Char => Some(Self::Char),
            ExpressionType::Struct(identifier) => Some(Self::Struct(identifier)),
            ExpressionType::Enum(identifier) => Some(Self::Enum(identifier)),
            _ => None,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ExpressionType {
    Boolean,
    String,
    Integer(IntegerKind),
    Float(FloatKind),
    Char,
    Buffer,
    List(ArrayElementType),
    Struct(StructId),
    Enum(EnumId),
    Array {
        element: ArrayElementType,
        length: usize,
    },
    Void,
    NonBoolean,
    Unresolved,
}

impl ExpressionType {
    // ====== classify_text_parser ====== //
    pub(crate) fn classify_text_parser(name: &str) -> Option<Self> {
        IntegerKind::read_parser_name(name).map(Self::Integer)
    }

    // ====== classify_integer_conversion ====== //
    pub(crate) fn classify_integer_conversion(name: &str) -> Option<Self> {
        IntegerKind::read_declared_name(name).map(Self::Integer)
    }

    // ====== classify_float_conversion ====== //
    pub(crate) fn classify_float_conversion(name: &str) -> Option<Self> {
        FloatKind::read_declared_name(name).map(Self::Float)
    }

    // ====== classify_declared_type ====== //
    pub fn classify_declared_type(name: &str) -> Self {
        if let Some(kind) = IntegerKind::read_declared_name(name) {
            return Self::Integer(kind);
        }
        if let Some(kind) = FloatKind::read_declared_name(name) {
            return Self::Float(kind);
        }
        match name {
            "bool" => Self::Boolean,
            "void" => Self::Void,
            "string" => Self::String,
            "char" => Self::Char,
            "buffer" => Self::Buffer,
            "i128" | "u128" | "isize" | "usize" => Self::NonBoolean,
            _ => Self::Unresolved,
        }
    }

    // ====== is_integer ====== //
    pub fn is_integer(self) -> bool {
        matches!(self, Self::Integer(_))
    }

    // ====== is_float ====== //
    pub fn is_float(self) -> bool {
        matches!(self, Self::Float(_))
    }

    // ====== is_numeric ====== //
    pub fn is_numeric(self) -> bool {
        matches!(self, Self::Integer(_) | Self::Float(_))
    }

    // ====== read_integer_kind ====== //
    pub fn read_integer_kind(self) -> Option<IntegerKind> {
        match self {
            Self::Integer(kind) => Some(kind),
            _ => None,
        }
    }

    // ====== read_float_kind ====== //
    pub fn read_float_kind(self) -> Option<FloatKind> {
        match self {
            Self::Float(kind) => Some(kind),
            _ => None,
        }
    }

    // ====== is_composite ====== //
    pub fn is_composite(self) -> bool {
        matches!(
            self,
            Self::Buffer | Self::List(_) | Self::Struct(_) | Self::Array { .. }
        )
    }

    // ====== split_list_type ====== //
    pub fn split_list_type(name: &str) -> Option<&str> {
        name.strip_prefix("list<")?.strip_suffix('>')
    }

    // ====== split_array_type ====== //
    pub fn split_array_type(name: &str) -> Option<(&str, &str)> {
        let stripped = name.strip_suffix(']')?;
        let bracket = stripped.rfind('[')?;
        Some((&stripped[..bracket], &stripped[bracket + 1..]))
    }

    // ====== is_deferred ====== //
    pub fn is_deferred(self) -> bool {
        matches!(self, Self::Unresolved | Self::NonBoolean)
    }
}
