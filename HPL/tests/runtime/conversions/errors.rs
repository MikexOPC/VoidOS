use super::assert_static_error;
use language_compiler::diagnostics::SemanticError;
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_conversions_require_exactly_one_argument ====== //
#[test]
fn test_conversions_require_exactly_one_argument() {
    for name in ["int", "u8", "i16", "i32", "u32", "i64", "u64"] {
        for arguments in ["", "1, 2"] {
            assert_static_error(&format!("int main() {{ {name}({arguments}); }}"), "E0214");
        }
    }
}

// ====== test_conversions_reject_non_integer_arguments ====== //
#[test]
fn test_conversions_reject_non_integer_arguments() {
    for name in ["int", "u8", "i16", "i32", "u32", "i64", "u64"] {
        for argument in ["true", "\"42\"", "1 == 1"] {
            let source = format!("int main() {{ {name}({argument}); }}");
            assert_static_error(&source, "E0215");
            let diagnostics = check_source(&source, ParseLimits::default());
            let span = diagnostics[0].span;
            assert_eq!(
                &source[span.start.byte_offset..span.end.byte_offset],
                argument
            );
        }
    }
}

// ====== test_conversion_rejects_void_and_suppresses_unknown_name_cascades ====== //
#[test]
fn test_conversion_rejects_void_and_suppresses_unknown_name_cascades() {
    assert_static_error("int main() { int(print(\"ciao\")); }", "E0218");
    assert_static_error("int main() { i64(sconosciuto); }", "E0204");
}

// ====== test_conversion_names_cannot_be_redefined_as_functions ====== //
#[test]
fn test_conversion_names_cannot_be_redefined_as_functions() {
    for name in ["u8", "i16", "i32", "u32", "i64", "u64"] {
        let declaration = format!("function {name}(): int {{ return 1; }}");
        let source = format!("{declaration} int main() {{}}");
        assert_static_error(&source, "E0219");
        let diagnostics = check_source(&source, ParseLimits::default());
        assert_eq!(diagnostics[0].span.start.byte_offset, 0);
        assert_eq!(diagnostics[0].span.end.byte_offset, declaration.len());
    }
    assert_static_error("function int(): i16 { return 1; } int main() {}", "E0101");
}

// ====== test_reserved_conversion_diagnostic_matches_catalog ====== //
#[test]
fn test_reserved_conversion_diagnostic_matches_catalog() {
    assert_eq!(
        SemanticError::ReservedConversionName.describe_error(),
        (
            "E0219",
            "Il nome della funzione è riservato a una conversione intera.",
            "Scegli un nome diverso da int, u8, i16, i32, u32, i64 e u64 per la funzione.",
        )
    );
}
