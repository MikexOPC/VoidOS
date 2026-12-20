use super::{assert_same_output, compare_engines};
use language_compiler::runtime::RuntimeLimits;

// ====== test_ir_print_preserves_decoded_escapes_and_placeholders ====== //
#[test]
fn test_ir_print_preserves_decoded_escapes_and_placeholders() {
    let source = r#"int main() { print("\\n \"%s\" %% %d\n", "città", 42); }"#;
    assert_same_output(source, b"", "\\n \"città\" % 42\n");
}

// ====== test_ir_input_destinations_and_value_reads_match_ast ====== //
#[test]
fn test_ir_input_destinations_and_value_reads_match_ast() {
    let source = r#"int main() { string nome = "prima"; string copia = nome; getline(&let nome);
        int numero = 0; getline(&let numero); int grande: i64 = parse_i64(getline());
        print("%s %s %d %d", nome, copia, numero + 1, grande); }"#;
    assert_same_output(
        source,
        "città\r\n20\n40000".as_bytes(),
        "città prima 21 40000",
    );
}

// ====== test_ir_input_distinguishes_eof_empty_utf8_and_numeric_errors ====== //
#[test]
fn test_ir_input_distinguishes_eof_empty_utf8_and_numeric_errors() {
    for input in [
        b"".as_slice(),
        b"\n",
        b"\xff\n",
        b" 12\n",
        b"1.5\n",
        b"40000\n",
        b"999999999999999999999x\n",
    ] {
        let source =
            "int main() { int numero: i16 = 7; print(\"Numero? \"); getline(&let numero); }";
        let report = compare_engines(source, input, RuntimeLimits::default());
        assert_eq!(report.diagnostics.len(), 1);
        assert_eq!(report.output, "Numero? ");
    }
    assert_same_output(
        r#"int main() { string nome = "prima"; getline(&let nome); print("[%s]", nome); }"#,
        b"\n",
        "[]",
    );
}

// ====== test_ir_parses_numeric_text_without_reinterpreting_source_strings ====== //
#[test]
fn test_ir_parses_numeric_text_without_reinterpreting_source_strings() {
    assert_same_output(
        r#"int main() { print("%d %d", parse_int("+00042"), parse_i64("-9223372036854775808")); }"#,
        b"",
        "42 -9223372036854775808",
    );
    for text in ["", "abc", " 1", "1.0", "40000", "999999999999999999x"] {
        let source = format!("int main() {{ parse_int(\"{text}\"); }}");
        compare_engines(&source, b"", RuntimeLimits::default());
    }
}
