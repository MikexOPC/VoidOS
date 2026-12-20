use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== assert_static_error ====== //
fn assert_static_error(source: &str, code: &str) {
    let diagnostics = check_source(source, ParseLimits::default());
    assert_eq!(diagnostics.len(), 1, "{source}: {diagnostics:?}");
    assert_eq!(diagnostics[0].kind.describe_error().0, code);
}

// ====== test_text_parsers_require_one_string_argument ====== //
#[test]
fn test_text_parsers_require_one_string_argument() {
    for name in ["parse_int", "parse_i64"] {
        for (arguments, code) in [
            ("", "E0214"),
            ("\"1\", \"2\"", "E0214"),
            ("1", "E0215"),
            ("true", "E0215"),
            ("print(\"x\")", "E0218"),
            ("sconosciuto", "E0204"),
        ] {
            assert_static_error(&format!("int main() {{ {name}({arguments}); }}"), code);
        }
    }
}

// ====== test_text_parser_result_types_require_explicit_numeric_conversion ====== //
#[test]
fn test_text_parser_result_types_require_explicit_numeric_conversion() {
    assert_static_error(r#"int main() { int numero = parse_i64("42"); }"#, "E0215");
    assert_static_error(
        r#"int main() { int numero: i64 = parse_int("42"); }"#,
        "E0215",
    );
    assert_static_error(r#"int main() { int numero = int("42"); }"#, "E0215");
}

// ====== test_text_parser_names_cannot_be_redefined ====== //
#[test]
fn test_text_parser_names_cannot_be_redefined() {
    for name in ["parse_int", "parse_i64"] {
        let declaration = format!("function {name}(string testo): int {{ return 1; }}");
        let source = format!("{declaration} int main() {{}}");
        assert_static_error(&source, "E0220");
        let diagnostics = check_source(&source, ParseLimits::default());
        assert_eq!(diagnostics[0].span.start.byte_offset, 0);
        assert_eq!(diagnostics[0].span.end.byte_offset, declaration.len());
    }
}
