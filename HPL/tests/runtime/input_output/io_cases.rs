use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{RuntimeLimits, StreamChannel, execute_source_with_io};
use std::cell::RefCell;
use std::io::{self, BufRead, Cursor, Read, Write};
use std::rc::Rc;
#[path = "streams/mod.rs"]
mod streams;

struct FailingReader;

impl Read for FailingReader {
    // ====== read ====== //
    fn read(&mut self, _buffer: &mut [u8]) -> io::Result<usize> {
        Err(io::Error::other("lettura simulata"))
    }
}

impl BufRead for FailingReader {
    // ====== fill_buf ====== //
    fn fill_buf(&mut self) -> io::Result<&[u8]> {
        Err(io::Error::other("lettura simulata"))
    }
    // ====== consume ====== //
    fn consume(&mut self, _amount: usize) {}
}

struct FailingWriter;

impl Write for FailingWriter {
    // ====== write ====== //
    fn write(&mut self, _buffer: &[u8]) -> io::Result<usize> {
        Err(io::Error::other("scrittura simulata"))
    }
    // ====== flush ====== //
    fn flush(&mut self) -> io::Result<()> {
        Ok(())
    }
}

// ====== test_getline_reports_read_failure ====== //
#[test]
fn test_getline_reports_read_failure() {
    let report = execute_source_with_io(
        "int main() { getline(); }",
        ParseLimits::default(),
        RuntimeLimits::default(),
        &mut StreamChannel {
            input: &mut FailingReader,
            output: &mut io::sink(),
        },
    );
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0503");
}

// ====== test_print_reports_write_failure ====== //
#[test]
fn test_print_reports_write_failure() {
    let report = execute_source_with_io(
        r#"int main() { print("ciao"); }"#,
        ParseLimits::default(),
        RuntimeLimits::default(),
        &mut StreamChannel {
            input: &mut io::empty(),
            output: &mut FailingWriter,
        },
    );
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0505");
}

struct PromptReader {
    input: Cursor<Vec<u8>>,
    output: Rc<RefCell<Vec<u8>>>,
}

impl Read for PromptReader {
    // ====== read ====== //
    fn read(&mut self, buffer: &mut [u8]) -> io::Result<usize> {
        self.input.read(buffer)
    }
}

impl BufRead for PromptReader {
    // ====== fill_buf ====== //
    fn fill_buf(&mut self) -> io::Result<&[u8]> {
        assert_eq!(self.output.borrow().as_slice(), b"Nome? ");
        self.input.fill_buf()
    }
    // ====== consume ====== //
    fn consume(&mut self, amount: usize) {
        self.input.consume(amount);
    }
}

struct PromptWriter(Rc<RefCell<Vec<u8>>>);

impl Write for PromptWriter {
    // ====== write ====== //
    fn write(&mut self, buffer: &[u8]) -> io::Result<usize> {
        self.0.borrow_mut().extend_from_slice(buffer);
        Ok(buffer.len())
    }
    // ====== flush ====== //
    fn flush(&mut self) -> io::Result<()> {
        Ok(())
    }
}

// ====== test_prompt_is_written_before_reading_input ====== //
#[test]
fn test_prompt_is_written_before_reading_input() {
    let output = Rc::new(RefCell::new(Vec::new()));
    let mut reader = PromptReader {
        input: Cursor::new(b"Ada\n".to_vec()),
        output: Rc::clone(&output),
    };
    let mut writer = PromptWriter(output);
    let report = execute_source_with_io(
        r#"int main() { print("Nome? "); getline(); }"#,
        ParseLimits::default(),
        RuntimeLimits::default(),
        &mut StreamChannel {
            input: &mut reader,
            output: &mut writer,
        },
    );
    assert!(report.diagnostics.is_empty());
}
