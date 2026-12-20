use language_compiler::lexer::{TokenKind, lex_source};
use language_compiler::source_reader::SourceLimits;

// ====== test_lexer_recognizes_complete_main_token_sequence ====== //
#[test]
fn test_lexer_recognizes_complete_main_token_sequence() {
    let source = "int main() { int numero: i64 = 100; let numero = numero + 1; return 0; }";
    let report = lex_source(source, SourceLimits::default());
    assert!(report.diagnostics.is_empty());
    let actual: Vec<_> = report
        .tokens
        .iter()
        .map(|token| token.read_text(source))
        .collect();
    assert_eq!(
        actual,
        [
            "int", "main", "(", ")", "{", "int", "numero", ":", "i64", "=", "100", ";", "let",
            "numero", "=", "numero", "+", "1", ";", "return", "0", ";", "}"
        ]
    );
}

// ====== test_lexer_uses_longest_operator_match ====== //
#[test]
fn test_lexer_uses_longest_operator_match() {
    let source = "+ ++ - * / = == != < <= > >= && ||";
    let report = lex_source(source, SourceLimits::default());
    let actual: Vec<_> = report
        .tokens
        .iter()
        .map(|token| token.read_text(source))
        .collect();
    assert_eq!(
        actual,
        [
            "+", "++", "-", "*", "/", "=", "==", "!=", "<", "<=", ">", ">=", "&&", "||"
        ]
    );
}

// ====== test_lexer_skips_non_nested_comments ====== //
#[test]
fn test_lexer_skips_non_nested_comments() {
    let source = "/* esterno /* non annidato */ int // fine\r\nnumero";
    let report = lex_source(source, SourceLimits::default());
    assert_eq!(report.tokens.len(), 2);
    assert_eq!(report.tokens[1].span.start.line_number, 2);
}

// ====== test_lexer_preserves_raw_strings_without_decoding ====== //
#[test]
fn test_lexer_preserves_raw_strings_without_decoding() {
    let source = r#"print("ciao %s\n", nome);"#;
    let report = lex_source(source, SourceLimits::default());
    assert_eq!(report.tokens[2].kind, TokenKind::RawString);
    assert_eq!(report.tokens[2].read_text(source), r#""ciao %s\n""#);
}

// ====== test_lexer_counts_mixed_line_endings_and_unicode_columns ====== //
#[test]
fn test_lexer_counts_mixed_line_endings_and_unicode_columns() {
    let source = "// è\r\nint\rnumero\n= 1;";
    let report = lex_source(source, SourceLimits::default());
    let positions: Vec<_> = report
        .tokens
        .iter()
        .map(|token| (token.span.start.line_number, token.span.start.column_number))
        .collect();
    assert_eq!(positions, [(2, 1), (3, 1), (4, 1), (4, 3), (4, 4)]);
}

// ====== test_lexer_accepts_empty_source_and_initial_bom ====== //
#[test]
fn test_lexer_accepts_empty_source_and_initial_bom() {
    assert!(lex_source("", SourceLimits::default()).tokens.is_empty());
    let report = lex_source("\u{feff}int", SourceLimits::default());
    assert_eq!(report.tokens[0].span.start.column_number, 1);
}

// ====== test_lexer_reads_struct_keyword_and_dot_symbol ====== //
#[test]
fn test_lexer_reads_struct_keyword_and_dot_symbol() {
    let source = "struct a.b";
    let report = lex_source(source, SourceLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    let texts: Vec<_> = report
        .tokens
        .iter()
        .map(|token| (token.kind, token.read_text(source)))
        .collect();
    assert_eq!(
        texts,
        [
            (TokenKind::Keyword, "struct"),
            (TokenKind::Identifier, "a"),
            (TokenKind::Symbol, "."),
            (TokenKind::Identifier, "b"),
        ]
    );
}
