use super::{assert_program_output, execute_program};

// ====== test_runtime_truncates_division_toward_zero ====== //
#[test]
fn test_runtime_truncates_division_toward_zero() {
    assert_program_output("int main() { print(\"%d %d\", -7 / 2, 7 / -2); }", "-3 -3");
}

// ====== test_runtime_reports_checked_overflow ====== //
#[test]
fn test_runtime_reports_checked_overflow() {
    for body in [
        "int numero: i16 = 32767 + 1;",
        "int numero: i16 = -32768; let numero = -numero;",
        "int numero: i16 = 32767; numero++;",
    ] {
        let source = format!("int main() {{ {body} }}");
        let report = execute_program(&source);
        assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0403");
    }
}

// ====== test_runtime_reports_wide_division_overflow ====== //
#[test]
fn test_runtime_reports_wide_division_overflow() {
    let source = "int main() { int numero: i64 = -9223372036854775808; let numero = numero / -1; }";
    assert_eq!(
        execute_program(source).diagnostics[0]
            .kind
            .describe_error()
            .0,
        "E0403"
    );
}

// ====== test_runtime_reports_division_by_zero_position ====== //
#[test]
fn test_runtime_reports_division_by_zero_position() {
    let report = execute_program("int main() {\nint numero = 1 / 0;\n}");
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0404");
    assert_eq!(report.diagnostics[0].span.start.line_number, 2);
    assert_eq!(report.diagnostics[0].span.start.column_number, 14);
    assert_eq!(report.diagnostics[0].span.end.column_number, 19);
}

// ====== test_runtime_prints_minimum_integers ====== //
#[test]
fn test_runtime_prints_minimum_integers() {
    let source = "int main() { int piccolo = -32768; int grande: i64 = -9223372036854775808; print(\"%d %d\", piccolo, grande); }";
    assert_program_output(source, "-32768 -9223372036854775808");
}
