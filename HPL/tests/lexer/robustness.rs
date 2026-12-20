use language_compiler::diagnostics::ErrorKind;
use language_compiler::lexer::lex_source;
use language_compiler::source_reader::SourceLimits;

// ====== test_lexer_enforces_source_limit ====== //
#[test]
fn test_lexer_enforces_source_limit() {
    let limits = SourceLimits {
        maximum_bytes: 4,
        ..SourceLimits::default()
    };
    assert_eq!(
        lex_source("12345", limits).diagnostics[0].kind,
        ErrorKind::SourceLimit
    );
}

// ====== test_lexer_enforces_line_limit ====== //
#[test]
fn test_lexer_enforces_line_limit() {
    let limits = SourceLimits {
        maximum_line_bytes: 4,
        ..SourceLimits::default()
    };
    assert_eq!(
        lex_source("12345", limits).diagnostics[0].kind,
        ErrorKind::LineLimit
    );
}

// ====== test_lexer_enforces_token_limit ====== //
#[test]
fn test_lexer_enforces_token_limit() {
    let limits = SourceLimits {
        maximum_tokens: 1,
        ..SourceLimits::default()
    };
    assert_eq!(
        lex_source("int numero", limits).diagnostics[0].kind,
        ErrorKind::TokenLimit
    );
}

// ====== test_lexer_enforces_error_limit ====== //
#[test]
fn test_lexer_enforces_error_limit() {
    let limits = SourceLimits {
        maximum_errors: 2,
        ..SourceLimits::default()
    };
    assert_eq!(lex_source("@@@@@", limits).diagnostics.len(), 2);
}

// ====== test_lexer_reports_unclosed_comment_string_and_null ====== //
#[test]
fn test_lexer_reports_unclosed_comment_string_and_null() {
    let cases = [
        ("/*", ErrorKind::UnclosedComment),
        ("\"ciao", ErrorKind::UnclosedString),
        ("int\0", ErrorKind::NullCharacter),
    ];
    for (source, expected_kind) in cases {
        assert_eq!(
            lex_source(source, SourceLimits::default()).diagnostics[0].kind,
            expected_kind
        );
    }
}

// ====== test_lexer_recovers_after_unknown_characters_and_strings ====== //
#[test]
fn test_lexer_recovers_after_unknown_characters_and_strings() {
    let source = "@\"ciao\nint numero";
    let report = lex_source(source, SourceLimits::default());
    assert_eq!(report.diagnostics.len(), 2);
    assert_eq!(report.tokens[0].read_text(source), "int");
}

// ====== test_lexer_does_not_convert_long_integer_literals ====== //
#[test]
fn test_lexer_does_not_convert_long_integer_literals() {
    let source = "9".repeat(4096);
    let report = lex_source(&source, SourceLimits::default());
    assert!(report.diagnostics.is_empty());
    assert_eq!(report.tokens.len(), 1);
}

// ====== test_lexer_terminates_on_deterministic_mutated_inputs ====== //
#[test]
fn test_lexer_terminates_on_deterministic_mutated_inputs() {
    let alphabet = ['a', '1', ' ', '\n', '\r', '/', '*', '"', '\\', '@', 'é'];
    for seed in 0..256_usize {
        let source: String = (0..128)
            .map(|index| alphabet[(seed + index * 7) % alphabet.len()])
            .collect();
        let report = lex_source(&source, SourceLimits::default());
        assert!(report.diagnostics.len() <= 20);
        assert_eq!(report, lex_source(&source, SourceLimits::default()));
    }
}
