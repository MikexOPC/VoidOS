mod input_request;
mod output_request;
mod reading;
use crate::diagnostics::{ErrorKind, InputError};
pub(super) use input_request::InputRequest;
pub(super) use output_request::OutputRequest;
use std::io::{BufRead, Write};

#[derive(Clone, Copy)]
pub struct InputLimits {
    pub maximum_line_bytes: usize,
    pub maximum_text_bytes: usize,
}

pub trait RuntimeChannel {
    // ====== read_line ====== //
    fn read_line(&mut self, limits: InputLimits) -> Result<String, ErrorKind>;
    // ====== write_output ====== //
    fn write_output(&mut self, text: &str) -> Result<(), ErrorKind>;
}

pub struct StreamChannel<'channel> {
    pub input: &'channel mut dyn BufRead,
    pub output: &'channel mut dyn Write,
}

impl RuntimeChannel for StreamChannel<'_> {
    // ====== read_line ====== //
    fn read_line(&mut self, limits: InputLimits) -> Result<String, ErrorKind> {
        reading::read_line(self.input, limits)
    }

    // ====== write_output ====== //
    fn write_output(&mut self, text: &str) -> Result<(), ErrorKind> {
        self.output
            .write_all(text.as_bytes())
            .and_then(|()| self.output.flush())
            .map_err(|_| ErrorKind::Input(InputError::WriteFailure))
    }
}
