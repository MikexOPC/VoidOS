use super::super::assert_program_output;

// ====== test_text_parsers_return_values_of_the_declared_width ====== //
#[test]
fn test_text_parsers_return_values_of_the_declared_width() {
    let source = r#"int main() { int piccolo = parse_int("-32768");
        int grande: i64 = parse_i64("9223372036854775807"); print("%d %d", piccolo, grande); }"#;
    assert_program_output(source, "-32768 9223372036854775807");
}

// ====== test_text_parser_does_not_modify_source_string ====== //
#[test]
fn test_text_parser_does_not_modify_source_string() {
    let source = r#"int main() { const string testo = "+00042"; int numero = parse_int(testo);
        print("%s %d", testo, numero); }"#;
    assert_program_output(source, "+00042 42");
}

// ====== test_text_parser_evaluates_argument_once ====== //
#[test]
fn test_text_parser_evaluates_argument_once() {
    let source = r#"int chiamate = 0;
        function prossimo(): string { chiamate++; return "42"; }
        int main() { int numero = parse_int(prossimo()); print("%d %d", numero, chiamate); }"#;
    assert_program_output(source, "42 1");
}

// ====== test_text_parsers_preserve_argument_order ====== //
#[test]
fn test_text_parsers_preserve_argument_order() {
    let source = r#"function marca(string testo): string { print("%s", testo); return testo; }
        int main() { print("=%d %d", parse_int(marca("1")), parse_i64(marca("2"))); }"#;
    assert_program_output(source, "12=1 2");
}

// ====== test_text_parsers_work_in_globals_functions_and_arithmetic ====== //
#[test]
fn test_text_parsers_work_in_globals_functions_and_arithmetic() {
    let source = r#"int globale: i64 = parse_i64("40000");
        function leggi(string testo): int { return parse_int(testo); }
        int main() { print("%d %d", globale + 1, leggi("42")); }"#;
    assert_program_output(source, "40001 42");
}

// ====== test_unexecuted_text_parsing_does_not_produce_runtime_errors ====== //
#[test]
fn test_unexecuted_text_parsing_does_not_produce_runtime_errors() {
    let source = r#"int main() { if (false) { parse_int("abc"); }
        if (true || parse_i64("99999999999999999999999") == 0) { print("ok"); } }"#;
    assert_program_output(source, "ok");
}
