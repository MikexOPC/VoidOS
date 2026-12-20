use super::{assert_same_output, compare_engines};
use language_compiler::runtime::RuntimeLimits;

// ====== test_ir_checked_arithmetic_and_signed_division_match_ast ====== //
#[test]
fn test_ir_checked_arithmetic_and_signed_division_match_ast() {
    let source = r#"int main() { print("%d %d %d %d %d", 4 + 2, 4 - 2, 4 * 2, -7 / 2, 7 / -2); }"#;
    assert_same_output(source, b"", "6 2 8 -3 -3");
}

// ====== test_ir_overflow_and_division_errors_keep_exact_spans ====== //
#[test]
fn test_ir_overflow_and_division_errors_keep_exact_spans() {
    for statement in [
        "int numero: i16 = 32767 + 1;",
        "int numero: i16 = -32768 - 1;",
        "int numero: i16 = 300 * 300;",
        "int numero: i16 = -32768; int opposto: i16 = -numero;",
        "int numero = 1 / 0;",
        "int numero: i64 = -9223372036854775808; int risultato: i64 = numero / -1;",
        "int numero: i16 = 32767; numero++;",
    ] {
        let source = format!("int main() {{ print(\"prima\");\n{statement} }}");
        let report = compare_engines(&source, b"", RuntimeLimits::default());
        assert_eq!(report.output, "prima");
        assert_eq!(report.diagnostics.len(), 1);
    }
}

// ====== test_ir_numeric_conversions_preserve_width_and_errors ====== //
#[test]
fn test_ir_numeric_conversions_preserve_width_and_errors() {
    assert_same_output(
        r#"int main() { int piccolo = -32768; int grande: i64 = i64(piccolo);
        print("%d %d", grande, i16(grande)); }"#,
        b"",
        "-32768 -32768",
    );
    let report = compare_engines(
        "int main() { int grande: i64 = 40000; int piccolo: i16 = i16(grande); }",
        b"",
        RuntimeLimits::default(),
    );
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0403");
}

// ====== test_ir_comparisons_and_string_equality_match_ast ====== //
#[test]
fn test_ir_comparisons_and_string_equality_match_ast() {
    let source = r#"int main() { if (1 < 2 && 2 <= 2 && 3 > 2 && 3 >= 3 && true == true && false != true) { print("numeri "); }
        string nome = "città"; if (nome == "città" && nome != "altro") { print("testo"); } }"#;
    assert_same_output(source, b"", "numeri testo");
}

// ====== test_ir_generated_arithmetic_programs_match_ast ====== //
#[test]
fn test_ir_generated_arithmetic_programs_match_ast() {
    for left in [-32768, -200, -1, 0, 1, 200, 32767] {
        for right in [-2, -1, 0, 1, 2] {
            for operator in ["+", "-", "*", "/"] {
                let source = format!("int main() {{ print(\"%d\", {left} {operator} {right}); }}");
                compare_engines(&source, b"", RuntimeLimits::default());
            }
        }
    }
}

// ====== test_ir_integer_kind_edges_match_ast ====== //
#[test]
fn test_ir_integer_kind_edges_match_ast() {
    for (kind, minimum, maximum) in [
        ("u8", "0", "255"),
        ("i16", "-32768", "32767"),
        ("i32", "-2147483648", "2147483647"),
        ("u32", "0", "4294967295"),
        ("i64", "-9223372036854775808", "9223372036854775807"),
        ("u64", "0", "18446744073709551615"),
    ] {
        for operator in ["+", "-", "*", "/"] {
            for (left, right) in [
                (maximum, "1"),
                (minimum, "1"),
                (maximum, "2"),
                (maximum, maximum),
            ] {
                let source = format!(
                    "int main() {{ int a: {kind} = {left}; int b: {kind} = {right}; int c: {kind} = a {operator} b; print(\"%d\", c); }}"
                );
                compare_engines(&source, b"", RuntimeLimits::default());
            }
        }
    }
}

// ====== test_ir_integer_kind_conversions_match_ast ====== //
#[test]
fn test_ir_integer_kind_conversions_match_ast() {
    for body in [
        "int a = 300; print(\"%d\", u8(a));",
        "int a = -1; print(\"%d\", u32(a));",
        "int a: i64 = 5; print(\"%d\", u64(a) + u64(1));",
        "int a: u64 = 18446744073709551615; print(\"%d\", i64(a));",
        "print(\"%d\", parse_u8(\"255\") + parse_u8(\"0\"));",
    ] {
        compare_engines(
            &format!("int main() {{ {body} }}"),
            b"",
            RuntimeLimits::default(),
        );
    }
}
