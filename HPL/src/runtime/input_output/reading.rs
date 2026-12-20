use crate::diagnostics::{ErrorKind, InputError, RuntimeError};
use std::io::{BufRead, ErrorKind as IoErrorKind};

// ====== read_line ====== //
pub(super) fn read_line(input: &mut dyn BufRead, limits: InputLimits) -> Result<String, ErrorKind> {
    let mut bytes = Vec::new();
    loop {
        let available = match input.fill_buf() {
            Ok(available) => available,
            Err(error) if error.kind() == IoErrorKind::Interrupted => continue,
            Err(_) => return Err(ErrorKind::Input(InputError::ReadFailure)),
        };
        if available.is_empty() {
            break;
        }
        let count = available
            .iter()
            .position(|&byte| byte == b'\n')
            .map_or(available.len(), |position| position + 1);
        check_length(bytes.len(), count, limits)?;
        let has_newline = available[count - 1] == b'\n';
        bytes.extend_from_slice(&available[..count]);
        input.consume(count);
        if has_newline {
            break;
        }
    }
    decode_line(bytes)
}

// ====== check_length ====== //
fn check_length(current: usize, added: usize, limits: InputLimits) -> Result<(), ErrorKind> {
    let length = current
        .checked_add(added)
        .ok_or(ErrorKind::Input(InputError::LineLimit))?;
    let text_limit = limits.maximum_text_bytes.saturating_add(2);
    if length > limits.maximum_line_bytes && limits.maximum_line_bytes <= text_limit {
        return Err(ErrorKind::Input(InputError::LineLimit));
    }
    if length > text_limit {
        return Err(ErrorKind::Runtime(RuntimeError::ResourceLimit));
    }
    Ok(())
}

// ====== decode_line ====== //
fn decode_line(mut bytes: Vec<u8>) -> Result<String, ErrorKind> {
    if bytes.is_empty() {
        return Err(ErrorKind::Input(InputError::EndOfInput));
    }
    if bytes.last() == Some(&b'\n') {
        bytes.pop();
        if bytes.last() == Some(&b'\r') {
            bytes.pop();
        }
    }
    String::from_utf8(bytes).map_err(|_| ErrorKind::Input(InputError::InvalidEncoding))
}
use super::InputLimits;
