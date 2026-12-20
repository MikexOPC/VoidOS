use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_check_accepts_integer_boundaries ====== //
#[test]
fn test_check_accepts_integer_boundaries() {
    for declaration in [
        "int numero = 2147483647;",
        "int numero = -2147483648;",
        "int numero: i16 = 32767;",
        "int numero: i16 = -32768;",
        "int numero: u8 = 255;",
        "int numero: u32 = 4294967295;",
        "int numero: u64 = 18446744073709551615;",
        "int numero: i64 = 9223372036854775807;",
        "int numero: i64 = -9223372036854775808;",
    ] {
        assert!(check_source(declaration, ParseLimits::default()).is_empty());
    }
}

// ====== test_check_rejects_out_of_range_literal ====== //
#[test]
fn test_check_rejects_out_of_range_literal() {
    for literal in [
        "2147483648",
        "-2147483649",
        "9999999999999999999999999999999999999",
    ] {
        let source = format!("int numero = {literal};");
        let errors = check_source(&source, ParseLimits::default());
        assert_eq!(errors.len(), 1);
        assert_eq!(
            errors[0].kind.describe_error(),
            (
                "E0217",
                "Il letterale intero non rientra nel tipo richiesto.",
                "Usa un valore rappresentabile o un contesto intero più ampio."
            )
        );
    }
}

// ====== test_check_rejects_out_of_range_wide_literal ====== //
#[test]
fn test_check_rejects_out_of_range_wide_literal() {
    for literal in ["9223372036854775808", "-9223372036854775809"] {
        let source = format!("int numero: i64 = {literal};");
        assert_eq!(
            check_source(&source, ParseLimits::default())[0]
                .kind
                .describe_error()
                .0,
            "E0217"
        );
    }
}

// ====== test_check_types_literals_from_parameter_and_return ====== //
#[test]
fn test_check_types_literals_from_parameter_and_return() {
    let source = "function numero(int valore: i64): i64 { return 40000; } int main() { int grande: i64 = numero(40000); }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_types_literals_from_wide_operand ====== //
#[test]
fn test_check_types_literals_from_wide_operand() {
    let source =
        "int main() { int grande: i64 = 40000; if (grande > 40000) {} if (40000 == grande) {} }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_check_uses_i32_without_numeric_context ====== //
#[test]
fn test_check_uses_i32_without_numeric_context() {
    let errors = check_source(
        "int main() { print(\"%d\", 3000000000); }",
        ParseLimits::default(),
    );
    assert_eq!(errors.len(), 1);
    assert_eq!(errors[0].kind.describe_error().0, "E0217");
}
