use super::super::{assert_program_output, execute_program};

// ====== test_integer_conversions_preserve_boundary_values ====== //
#[test]
fn test_integer_conversions_preserve_boundary_values() {
    for value in [-32768, -1, 0, 1, 32767] {
        let source = format!(
            "int main() {{ int originale = {value}; int grande: i64 = i64(originale);
            int copia = int(grande); print(\"%d %d %d\", originale, grande, i16(copia)); }}"
        );
        assert_program_output(&source, &format!("{value} {value} {value}"));
    }
}

// ====== test_i64_conversions_preserve_full_range ====== //
#[test]
fn test_i64_conversions_preserve_full_range() {
    for value in [i64::MIN, i64::MAX] {
        let source =
            format!("int main() {{ int numero: i64 = i64({value}); print(\"%d\", i64(numero)); }}");
        assert_program_output(&source, &value.to_string());
    }
}

// ====== test_narrowing_rejects_out_of_range_values ====== //
#[test]
fn test_narrowing_rejects_out_of_range_values() {
    for value in [i64::MIN, -32769, 32768, i64::MAX] {
        let source =
            format!("int main() {{ int grande: i64 = {value}; int piccolo: i16 = i16(grande); }}");
        let report = execute_program(&source);
        assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0403");
        let span = report.diagnostics[0].span;
        assert_eq!(
            &source[span.start.byte_offset..span.end.byte_offset],
            "i16(grande)"
        );
    }
}

// ====== test_conversion_evaluates_argument_once ====== //
#[test]
fn test_conversion_evaluates_argument_once() {
    let source = r#"int chiamate = 0;
        function prossimo(): int { let chiamate = chiamate + 1; return chiamate; }
        int main() { int numero: i64 = i64(prossimo()); print("%d %d", numero, chiamate); }"#;
    assert_program_output(source, "1 1");
}

// ====== test_conversions_preserve_argument_order ====== //
#[test]
fn test_conversions_preserve_argument_order() {
    let source = r#"function marca(int numero): int { print("%d", numero); return numero; }
        int main() { print("=%d", i64(marca(1)) + i64(marca(2))); }"#;
    assert_program_output(source, "12=3");
}

// ====== test_conversions_work_in_parameters_results_and_globals ====== //
#[test]
fn test_conversions_work_in_parameters_results_and_globals() {
    let source = r#"int globale: i64 = i64(42);
        function riduci(int numero: i64): int { return int(numero); }
        int main() { print("%d", riduci(globale)); }"#;
    assert_program_output(source, "42");
}
