use super::program::StructId;
use crate::integer_kind::{FloatKind, IntegerKind};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ArrayElementType {
    Boolean,
    Integer(IntegerKind),
    Float(FloatKind),
    Char,
    String,
    Struct(StructId),
}

impl ArrayElementType {
    // ====== to_primitive_type ====== //
    pub fn to_primitive_type(self) -> PrimitiveType {
        match self {
            Self::Boolean => PrimitiveType::Boolean,
            Self::Integer(kind) => PrimitiveType::Integer(kind),
            Self::Float(kind) => PrimitiveType::Float(kind),
            Self::Char => PrimitiveType::Char,
            Self::String => PrimitiveType::String,
            Self::Struct(identifier) => PrimitiveType::Struct(identifier),
        }
    }

    // ====== from_primitive_type ====== //
    pub fn from_primitive_type(value_type: PrimitiveType) -> Option<Self> {
        match value_type {
            PrimitiveType::Boolean => Some(Self::Boolean),
            PrimitiveType::Integer(kind) => Some(Self::Integer(kind)),
            PrimitiveType::Float(kind) => Some(Self::Float(kind)),
            PrimitiveType::Char => Some(Self::Char),
            PrimitiveType::String => Some(Self::String),
            PrimitiveType::Struct(identifier) => Some(Self::Struct(identifier)),
            _ => None,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PrimitiveType {
    Boolean,
    Integer(IntegerKind),
    Float(FloatKind),
    Char,
    String,
    Buffer,
    List(ArrayElementType),
    Struct(StructId),
    Array {
        element: ArrayElementType,
        length: usize,
    },
    Void,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum BinaryOperator {
    CheckedAdd,
    CheckedSubtract,
    CheckedMultiply,
    CheckedDivide,
    CheckedRemainder,
    BitwiseAnd,
    BitwiseXor,
    BitwiseOr,
    CheckedShiftLeft,
    CheckedShiftRight,
    Equal,
    NotEqual,
    Less,
    LessOrEqual,
    Greater,
    GreaterOrEqual,
    ShortCircuitAnd,
    ShortCircuitOr,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum BuiltinFunction {
    Print,
    ReadLine,
    ReadInto,
    ConvertInteger(IntegerKind),
    ConvertFloat(FloatKind),
    ParseInteger(IntegerKind),
    BufferNew,
    BufferLen,
    BufferGet,
    BufferSet,
    BufferCopy,
    ListNew,
    ListPush,
    ListPop,
    ListLen,
    UiOpen,
    UiFrame,
    UiClear,
    UiRect,
    UiButton,
    UiText,
    UiTextInt,
    UiPresent,
    UiClose,
    UiAnimInit,
    UiMaximizedSize,
    UiAnimStart,
    UiAnimGet,
    UiWidth,
    UiHeight,
    UiShadow,
    UiPollKey,
    UiTextInput,
    UiInputGet,
    UiInputSet,
    UiInputFocused,
    UiClipPush,
    UiClipPop,
    UiScrollBegin,
    UiScrollEnd,
    UiScrollGet,
    UiScrollSet,
    StrLen,
    StrByteAt,
    StrSlice,
    StrConcat,
    IntToStr,
    ArgCount,
    ArgGet,
    FileExists,
    FileRead,
    FileWrite,
    SysExec,
}

impl BuiltinFunction {
    // ====== is_buffer_operation ====== //
    pub fn is_buffer_operation(self) -> bool {
        matches!(
            self,
            Self::BufferNew
                | Self::BufferLen
                | Self::BufferGet
                | Self::BufferSet
                | Self::BufferCopy
        )
    }

    // ====== is_list_operation ====== //
    pub fn is_list_operation(self) -> bool {
        matches!(
            self,
            Self::ListNew | Self::ListPush | Self::ListPop | Self::ListLen
        )
    }

    // ====== is_ui_operation ====== //
    pub fn is_ui_operation(self) -> bool {
        matches!(
            self,
            Self::UiOpen
                | Self::UiFrame
                | Self::UiClear
                | Self::UiRect
                | Self::UiButton
                | Self::UiText
                | Self::UiTextInt
                | Self::UiPresent
                | Self::UiClose
                | Self::UiAnimInit
                | Self::UiMaximizedSize
                | Self::UiAnimStart
                | Self::UiAnimGet
                | Self::UiWidth
                | Self::UiHeight
                | Self::UiShadow
                | Self::UiPollKey
                | Self::UiTextInput
                | Self::UiInputGet
                | Self::UiInputSet
                | Self::UiInputFocused
                | Self::UiClipPush
                | Self::UiClipPop
                | Self::UiScrollBegin
                | Self::UiScrollEnd
                | Self::UiScrollGet
                | Self::UiScrollSet
        )
    }

    // ====== is_std_operation ====== //
    pub fn is_std_operation(self) -> bool {
        matches!(
            self,
            Self::StrLen
                | Self::StrByteAt
                | Self::StrSlice
                | Self::StrConcat
                | Self::IntToStr
                | Self::ArgCount
                | Self::ArgGet
                | Self::FileExists
                | Self::FileRead
                | Self::FileWrite
                | Self::SysExec
        )
    }
}
