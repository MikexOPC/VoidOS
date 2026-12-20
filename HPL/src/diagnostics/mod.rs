mod error_kind;
mod kinds;
mod modules;
mod parser_error;
mod rendering;
pub use modules::ModuleError;

pub use error_kind::ErrorKind;
pub use kinds::{
    CodegenError, ControlFlowError, InputError, IntegerTextError, LoweringError, OutputError,
    RuntimeError, SemanticError,
};
pub use parser_error::ParserError;
pub use rendering::render_diagnostic;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Position {
    pub byte_offset: usize,
    pub line_number: usize,
    pub column_number: usize,
}

impl Default for Position {
    // ====== default ====== //
    fn default() -> Self {
        Self {
            byte_offset: 0,
            line_number: 1,
            column_number: 1,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Span {
    pub start: Position,
    pub end: Position,
}

impl Span {
    // ====== point ====== //
    pub fn point(position: Position) -> Self {
        Self {
            start: position,
            end: position,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Diagnostic {
    pub kind: ErrorKind,
    pub span: Span,
}

impl Diagnostic {
    // ====== new ====== //
    pub fn new(kind: ErrorKind, span: Span) -> Self {
        Self { kind, span }
    }
}
