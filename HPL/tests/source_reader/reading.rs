use language_compiler::diagnostics::ErrorKind;
use language_compiler::source_reader::{SourceLimits, read_source};
use std::path::Path;

// ====== test_reader_reads_versioned_example ====== //
#[test]
fn test_reader_reads_versioned_example() {
    let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/lexer/basic_program.hpl");
    let source = read_source(&path, SourceLimits::default()).expect("esempio leggibile");
    assert!(source.starts_with("int main()"));
}

// ====== test_reader_rejects_missing_file ====== //
#[test]
fn test_reader_rejects_missing_file() {
    let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("tests/fixtures/missing_source.hpl");
    assert_eq!(
        read_source(&path, SourceLimits::default())
            .unwrap_err()
            .kind,
        ErrorKind::ReadFile
    );
}

// ====== test_reader_enforces_byte_limit ====== //
#[test]
fn test_reader_enforces_byte_limit() {
    let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("examples/lexer/basic_program.hpl");
    let limits = SourceLimits {
        maximum_bytes: 4,
        ..SourceLimits::default()
    };
    assert_eq!(
        read_source(&path, limits).unwrap_err().kind,
        ErrorKind::SourceLimit
    );
}

// ====== test_reader_rejects_invalid_utf8 ====== //
#[test]
fn test_reader_rejects_invalid_utf8() {
    let path =
        Path::new(env!("CARGO_MANIFEST_DIR")).join("tests/source_reader/fixtures/invalid_utf8.bin");
    assert_eq!(
        read_source(&path, SourceLimits::default())
            .unwrap_err()
            .kind,
        ErrorKind::InvalidEncoding
    );
}
