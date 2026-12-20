const PARSER_NAME_PREFIX: &str = "parse_";
const DEFAULT_CONVERSION_NAME: &str = "int";

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FloatKind {
    F32,
    F64,
}

impl FloatKind {
    // ====== read_declared_name ====== //
    pub fn read_declared_name(name: &str) -> Option<Self> {
        match name {
            "float" => Some(Self::F32),
            "double" => Some(Self::F64),
            _ => None,
        }
    }

    // ====== read_name ====== //
    pub fn read_name(self) -> &'static str {
        match self {
            Self::F32 => "float",
            Self::F64 => "double",
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum IntegerKind {
    I8,
    U8,
    I16,
    U16,
    I32,
    U32,
    I64,
    U64,
}

pub const DEFAULT_INTEGER_KIND: IntegerKind = IntegerKind::I32;

// ====== parse_integer_literal ====== //
pub fn parse_integer_literal(text: &str) -> Option<u128> {
    if let Some(hex) = text.strip_prefix("0x").or_else(|| text.strip_prefix("0X")) {
        return u128::from_str_radix(hex, 16).ok();
    }
    if let Some(bin) = text.strip_prefix("0b").or_else(|| text.strip_prefix("0B")) {
        return u128::from_str_radix(bin, 2).ok();
    }
    text.parse::<u128>().ok()
}

impl IntegerKind {
    // ====== read_kind_name ====== //
    pub fn read_kind_name(name: &str) -> Option<Self> {
        match name {
            "i8" => Some(Self::I8),
            "u8" => Some(Self::U8),
            "i16" => Some(Self::I16),
            "u16" => Some(Self::U16),
            "i32" => Some(Self::I32),
            "u32" => Some(Self::U32),
            "i64" => Some(Self::I64),
            "u64" => Some(Self::U64),
            _ => None,
        }
    }

    // ====== read_declared_name ====== //
    pub fn read_declared_name(name: &str) -> Option<Self> {
        if name == DEFAULT_CONVERSION_NAME {
            return Some(DEFAULT_INTEGER_KIND);
        }
        Self::read_kind_name(name)
    }

    // ====== read_parser_name ====== //
    pub fn read_parser_name(name: &str) -> Option<Self> {
        name.strip_prefix(PARSER_NAME_PREFIX)
            .and_then(Self::read_declared_name)
    }

    // ====== is_reserved_name ====== //
    pub fn is_reserved_name(name: &str) -> bool {
        Self::read_declared_name(name).is_some() || Self::read_parser_name(name).is_some()
    }

    // ====== read_name ====== //
    pub fn read_name(self) -> &'static str {
        match self {
            Self::I8 => "i8",
            Self::U8 => "u8",
            Self::I16 => "i16",
            Self::U16 => "u16",
            Self::I32 => "i32",
            Self::U32 => "u32",
            Self::I64 => "i64",
            Self::U64 => "u64",
        }
    }

    // ====== read_minimum ====== //
    pub fn read_minimum(self) -> i128 {
        match self {
            Self::U8 | Self::U16 | Self::U32 | Self::U64 => 0,
            Self::I8 => i128::from(i8::MIN),
            Self::I16 => i128::from(i16::MIN),
            Self::I32 => i128::from(i32::MIN),
            Self::I64 => i128::from(i64::MIN),
        }
    }

    // ====== read_maximum ====== //
    pub fn read_maximum(self) -> i128 {
        match self {
            Self::I8 => i128::from(i8::MAX),
            Self::U8 => i128::from(u8::MAX),
            Self::I16 => i128::from(i16::MAX),
            Self::U16 => i128::from(u16::MAX),
            Self::I32 => i128::from(i32::MAX),
            Self::U32 => i128::from(u32::MAX),
            Self::I64 => i128::from(i64::MAX),
            Self::U64 => i128::from(u64::MAX),
        }
    }

    // ====== contains ====== //
    pub fn contains(self, value: i128) -> bool {
        (self.read_minimum()..=self.read_maximum()).contains(&value)
    }

    // ====== is_signed ====== //
    pub fn is_signed(self) -> bool {
        self.read_minimum() < 0
    }
}
