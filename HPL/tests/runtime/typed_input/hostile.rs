use language_compiler::lexer::lex_source;
use language_compiler::parser::{ParseLimits, parse_source};
use language_compiler::source_reader::SourceLimits;

// ====== test_lexer_distinguishes_access_and_logical_and ====== //
#[test]
fn test_lexer_distinguishes_access_and_logical_and() {
    let source = "&let numero && true & &let altro";
    let report = lex_source(source, SourceLimits::default());
    assert!(report.diagnostics.is_empty());
    let texts: Vec<_> = report
        .tokens
        .iter()
        .map(|token| token.read_text(source))
        .collect();
    assert_eq!(
        texts,
        ["&", "let", "numero", "&&", "true", "&", "&", "let", "altro"]
    );
}

// ====== test_typed_input_parser_terminates_on_mutated_access ====== //
#[test]
fn test_typed_input_parser_terminates_on_mutated_access() {
    for argument in [
        "&",
        "&&let numero",
        "&let",
        "&let let",
        "&let 1",
        "&/*",
        "&\0let numero",
    ] {
        let source = format!("int main() {{ int numero = 0; getline({argument}); }}");
        let report = parse_source(&source, ParseLimits::default());
        assert!(!report.diagnostics.is_empty(), "{source}");
        assert!(report.diagnostics.len() <= ParseLimits::default().maximum_errors);
        assert_eq!(report, parse_source(&source, ParseLimits::default()));
    }
}

// ====== test_typed_input_parser_limits_many_access_nodes ====== //
#[test]
fn test_typed_input_parser_limits_many_access_nodes() {
    let source = format!(
        "int main() {{ getline({}); }}",
        vec!["&let numero"; 1000].join(",")
    );
    let limits = ParseLimits {
        maximum_nodes: 20,
        ..ParseLimits::default()
    };
    let report = parse_source(&source, limits);
    assert!(
        report
            .diagnostics
            .iter()
            .any(|error| error.kind.describe_error().0 == "E0114")
    );
}
