use crate::diagnostics::{Diagnostic, ErrorKind, RuntimeError, Span};
use crate::runtime::{ExecutionResult, RuntimeChannel, value::Value};
use crate::standard_library::FormatPart;

pub(in crate::runtime) struct OutputRequest<'channel> {
    pub channel: &'channel mut dyn RuntimeChannel,
    pub output: &'channel mut String,
    pub maximum_bytes: usize,
    pub span: Span,
}

impl OutputRequest<'_> {
    // ====== write_parts ====== //
    pub fn write_parts(
        &mut self,
        parts: &[FormatPart],
        arguments: &[Value],
    ) -> ExecutionResult<()> {
        let mut arguments = arguments.iter().skip(1);
        for part in parts {
            let argument = if matches!(part, FormatPart::Text(_)) {
                None
            } else {
                arguments.next()
            };
            self.render_part(part, argument)?;
        }
        if arguments.next().is_some() {
            return Err(self.create_error(RuntimeError::Unsupported));
        }
        Ok(())
    }

    // ====== render_part ====== //
    fn render_part(&mut self, part: &FormatPart, argument: Option<&Value>) -> ExecutionResult<()> {
        match (part, argument) {
            (FormatPart::Text(text), _) => self.append_output(text),
            (FormatPart::Integer, Some(Value::Integer(value))) => {
                self.append_output(&value.to_string())
            }
            (FormatPart::Float, Some(Value::Float32(bits))) => {
                let value = f64::from(f32::from_bits(*bits));
                self.append_output(&format!("{value:.6}"))
            }
            (FormatPart::Float, Some(Value::Float64(bits))) => {
                let value = f64::from_bits(*bits);
                self.append_output(&format!("{value:.6}"))
            }
            (FormatPart::Character, Some(Value::Char(value))) => {
                let mut buffer = [0u8; 4];
                self.append_output(value.encode_utf8(&mut buffer))
            }
            (FormatPart::LiteralText, Some(Value::Text(storage))) => {
                self.append_output(&storage.text)
            }
            _ => Err(self.create_error(RuntimeError::Unsupported)),
        }
    }

    // ====== append_output ====== //
    fn append_output(&mut self, text: &str) -> ExecutionResult<()> {
        let length = self
            .output
            .len()
            .checked_add(text.len())
            .ok_or_else(|| self.create_error(RuntimeError::ResourceLimit))?;
        if length > self.maximum_bytes {
            return Err(self.create_error(RuntimeError::ResourceLimit));
        }
        self.channel
            .write_output(text)
            .map_err(|kind| Diagnostic::new(kind, self.span))?;
        self.output.push_str(text);
        Ok(())
    }

    // ====== create_error ====== //
    fn create_error(&self, error: RuntimeError) -> Diagnostic {
        Diagnostic::new(ErrorKind::Runtime(error), self.span)
    }
}
