use super::super::{assert_program_output, execute_program};
use super::assert_static_error;
mod text;

pub(super) const KIND_BOUNDARIES: &[(&str, &str, &str)] = &[
    ("u8", "0", "255"),
    ("i16", "-32768", "32767"),
    ("i32", "-2147483648", "2147483647"),
    ("u32", "0", "4294967295"),
    ("i64", "-9223372036854775808", "9223372036854775807"),
    ("u64", "0", "18446744073709551615"),
];

// ====== test_integer_kinds_hold_their_exact_boundaries ====== //
#[test]
fn test_integer_kinds_hold_their_exact_boundaries() {
    for &(kind, minimum, maximum) in KIND_BOUNDARIES {
        let source = format!(
            "int main() {{ int basso: {kind} = {minimum}; int alto: {kind} = {maximum};
            print(\"%d %d\", basso, alto); }}"
        );
        assert_program_output(&source, &format!("{minimum} {maximum}"));
    }
}

// ====== test_integer_kinds_report_overflow_beyond_their_range ====== //
#[test]
fn test_integer_kinds_report_overflow_beyond_their_range() {
    for body in [
        "int a: u8 = 255; a++;",
        "int a: u8 = 255; int b: u8 = a + 1;",
        "int a: u8 = 0; int b: u8 = a - 1;",
        "int a: u32 = 4294967295; a++;",
        "int a: u64 = 18446744073709551615; int b: u64 = a * 2;",
        "int a: u64 = 18446744073709551615; int b: u64 = a * a;",
        "int a: i32 = 2147483647; a++;",
        "int a = 2147483647; int b = a + 1;",
    ] {
        let report = execute_program(&format!("int main() {{ {body} }}"));
        assert_eq!(
            report.diagnostics[0].kind.describe_error().0,
            "E0403",
            "{body}"
        );
    }
}

// ====== test_plain_int_means_i32 ====== //
#[test]
fn test_plain_int_means_i32() {
    assert_program_output(
        r#"int main() { int numero = 2147483647; print("%d", numero); }"#,
        "2147483647",
    );
    assert_static_error("int main() { int numero = 2147483648; }", "E0217");
}

// ====== test_unsigned_kinds_reject_negation_and_negative_literals ====== //
#[test]
fn test_unsigned_kinds_reject_negation_and_negative_literals() {
    assert_static_error("int main() { int a: u8 = 1; int b: u8 = -a; }", "E0216");
    assert_static_error("int main() { int a: u8 = -1; }", "E0217");
    assert_static_error("int main() { int a: u64 = -1; }", "E0217");
}

// ====== test_integer_kinds_do_not_mix_without_conversion ====== //
#[test]
fn test_integer_kinds_do_not_mix_without_conversion() {
    assert_static_error("int main() { int a: u8 = 1; int b: i32 = a; }", "E0215");
    assert_static_error(
        "int main() { int a: u8 = 1; int b: u32 = 1; int c: u8 = a + b; }",
        "E0216",
    );
    assert_static_error("int main() { int a: u8 = 256; }", "E0217");
}

// ====== test_conversions_check_the_target_range ====== //
#[test]
fn test_conversions_check_the_target_range() {
    for body in [
        "int a = 300; u8(a);",
        "int a = -1; u32(a);",
        "int a: i64 = -1; u64(a);",
        "int a: u64 = 18446744073709551615; i64(a);",
    ] {
        let report = execute_program(&format!("int main() {{ {body} }}"));
        assert_eq!(
            report.diagnostics[0].kind.describe_error().0,
            "E0403",
            "{body}"
        );
    }
    assert_program_output(
        r#"int main() { int a: u8 = 200; print("%d", u64(a) + u64(1)); }"#,
        "201",
    );
}
