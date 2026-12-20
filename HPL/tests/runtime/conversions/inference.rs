use super::super::{assert_program_output, execute_program};
use super::assert_static_error;
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_conversion_supplies_literal_context ====== //
#[test]
fn test_conversion_supplies_literal_context() {
    assert_program_output(r#"int main() { print("%d", i64(40000)); }"#, "40000");
    assert_static_error("int main() { i16(40000); }", "E0217");
    assert_static_error("int main() { u8(256); }", "E0217");
}

// ====== test_conversion_supplies_untyped_arithmetic_context ====== //
#[test]
fn test_conversion_supplies_untyped_arithmetic_context() {
    assert_program_output(r#"int main() { print("%d", i64(32767 + 1)); }"#, "32768");
}

// ====== test_conversion_preserves_typed_operand_arithmetic ====== //
#[test]
fn test_conversion_preserves_typed_operand_arithmetic() {
    for source in [
        "int main() { int piccolo: i16 = 32767; i64(piccolo + 1); }",
        "function piccolo(): i16 { return 32767; } int main() { i64(piccolo() + 1); }",
    ] {
        assert!(check_source(source, ParseLimits::default()).is_empty());
        let report = execute_program(source);
        assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0403");
        let span = report.diagnostics[0].span;
        assert!(source[span.start.byte_offset..span.end.byte_offset].ends_with(" + 1"));
    }
}

// ====== test_check_does_not_execute_constant_conversions ====== //
#[test]
fn test_check_does_not_execute_constant_conversions() {
    let source = "int main() { i16(i64(40000)); }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
    assert_eq!(
        execute_program(source).diagnostics[0]
            .kind
            .describe_error()
            .0,
        "E0403"
    );
}

// ====== test_nested_conversions_have_exact_result_types ====== //
#[test]
fn test_nested_conversions_have_exact_result_types() {
    assert_program_output(
        r#"int main() { int numero: i64 = i64(int(i64(42))); print("%d", numero); }"#,
        "42",
    );
    assert_static_error("int main() { int numero = i64(42); }", "E0215");
    assert_static_error("int main() { int numero: i64 = int(42); }", "E0215");
}

// ====== test_conversion_overflow_occurs_only_on_executed_paths ====== //
#[test]
fn test_conversion_overflow_occurs_only_on_executed_paths() {
    let source = r#"int main() { if (false) { i16(i64(40000)); }
        if (true || i16(i64(40000)) == 0) { print("sicuro"); } }"#;
    assert_program_output(source, "sicuro");
}
