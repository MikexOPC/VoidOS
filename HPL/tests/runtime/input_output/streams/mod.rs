use language_compiler::diagnostics::{ErrorKind, InputError};
use language_compiler::runtime::{InputLimits, RuntimeChannel, StreamChannel};
use std::io::{self, BufRead, BufReader, Cursor, Read};

const LIMITS: InputLimits = InputLimits {
    maximum_line_bytes: 32,
    maximum_text_bytes: 30,
};

// ====== test_getline_handles_utf8_and_crlf_across_buffer_boundaries ====== //
#[test]
fn test_getline_handles_utf8_and_crlf_across_buffer_boundaries() {
    for capacity in 1..=8 {
        let mut input =
            BufReader::with_capacity(capacity, Cursor::new("è漢字\r\nseconda".as_bytes()));
        let mut output = io::sink();
        let mut channel = StreamChannel {
            input: &mut input,
            output: &mut output,
        };
        assert_eq!(channel.read_line(LIMITS), Ok("è漢字".to_string()));
        assert_eq!(channel.read_line(LIMITS), Ok("seconda".to_string()));
        assert_eq!(
            channel.read_line(LIMITS),
            Err(ErrorKind::Input(InputError::EndOfInput))
        );
    }
}

struct InterruptedReader {
    input: Cursor<Vec<u8>>,
    has_interrupted: bool,
}

impl Read for InterruptedReader {
    // ====== read ====== //
    fn read(&mut self, buffer: &mut [u8]) -> io::Result<usize> {
        self.input.read(buffer)
    }
}

impl BufRead for InterruptedReader {
    // ====== fill_buf ====== //
    fn fill_buf(&mut self) -> io::Result<&[u8]> {
        if !self.has_interrupted {
            self.has_interrupted = true;
            return Err(io::Error::from(io::ErrorKind::Interrupted));
        }
        self.input.fill_buf()
    }
    // ====== consume ====== //
    fn consume(&mut self, amount: usize) {
        self.input.consume(amount);
    }
}

// ====== test_getline_retries_interrupted_reads ====== //
#[test]
fn test_getline_retries_interrupted_reads() {
    let mut input = InterruptedReader {
        input: Cursor::new(b"Ada\n".to_vec()),
        has_interrupted: false,
    };
    let mut output = io::sink();
    let mut channel = StreamChannel {
        input: &mut input,
        output: &mut output,
    };
    assert_eq!(channel.read_line(LIMITS), Ok("Ada".to_string()));
}

// ====== test_getline_rejects_large_input_without_consuming_the_buffer ====== //
#[test]
fn test_getline_rejects_large_input_without_consuming_the_buffer() {
    let mut input = Cursor::new(vec![b'a'; 2 * 1024 * 1024]);
    let mut output = io::sink();
    let mut channel = StreamChannel {
        input: &mut input,
        output: &mut output,
    };
    assert_eq!(
        channel.read_line(LIMITS),
        Err(ErrorKind::Input(InputError::LineLimit))
    );
    assert_eq!(input.position(), 0);
}

// ====== test_limit_diagnostic_does_not_depend_on_buffer_capacity ====== //
#[test]
fn test_limit_diagnostic_does_not_depend_on_buffer_capacity() {
    let limits = InputLimits {
        maximum_line_bytes: 8,
        maximum_text_bytes: 1,
    };
    for capacity in [1, 2, 4, 16] {
        let mut input = BufReader::with_capacity(capacity, Cursor::new(b"abcdefghijkl\n"));
        let mut output = io::sink();
        let mut channel = StreamChannel {
            input: &mut input,
            output: &mut output,
        };
        let error = channel
            .read_line(limits)
            .expect_err("quota testuale superata");
        assert_eq!(error.describe_error().0, "E0407");
    }
}
