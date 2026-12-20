use std::fs::File;
use std::io::Read;
use std::path::Path;

use crate::diagnostics::{Diagnostic, ErrorKind, Position, Span};

const DEFAULT_MAXIMUM_BYTES: usize = 1024 * 1024;
const DEFAULT_MAXIMUM_LINE_BYTES: usize = 16 * 1024;
const DEFAULT_MAXIMUM_TOKENS: usize = 100_000;
const DEFAULT_MAXIMUM_ERRORS: usize = 20;

#[derive(Clone, Copy, Debug)]
pub struct SourceLimits {
    pub maximum_bytes: usize,
    pub maximum_line_bytes: usize,
    pub maximum_tokens: usize,
    pub maximum_errors: usize,
}

impl Default for SourceLimits {
    // ====== default ====== //

    fn default() -> Self {
        Self {
            maximum_bytes: DEFAULT_MAXIMUM_BYTES,
            maximum_line_bytes: DEFAULT_MAXIMUM_LINE_BYTES,
            maximum_tokens: DEFAULT_MAXIMUM_TOKENS,
            maximum_errors: DEFAULT_MAXIMUM_ERRORS,
        }
    }
}

// ====== read_source ====== //

pub fn read_source(path: &Path, limits: SourceLimits) -> Result<String, Diagnostic> {
    let initial_span = Span::point(Position::default());
    let file = File::open(path).map_err(|_| Diagnostic::new(ErrorKind::ReadFile, initial_span))?;
    let read_limit = u64::try_from(limits.maximum_bytes).unwrap_or(u64::MAX);
    let mut source_bytes = Vec::new();
    file.take(read_limit.saturating_add(1))
        .read_to_end(&mut source_bytes)
        .map_err(|_| Diagnostic::new(ErrorKind::ReadFile, initial_span))?;
    if source_bytes.len() > limits.maximum_bytes {
        return Err(Diagnostic::new(ErrorKind::SourceLimit, initial_span));
    }
    String::from_utf8(source_bytes)
        .map_err(|_| Diagnostic::new(ErrorKind::InvalidEncoding, initial_span))
}
