use super::assert_input_output;

// ====== test_typed_input_reads_integer_boundaries ====== //
#[test]
fn test_typed_input_reads_integer_boundaries() {
    for (declared_type, text) in [
        ("i16", "-32768"),
        ("i16", "+32767"),
        ("i64", "-9223372036854775808"),
        ("i64", "9223372036854775807"),
    ] {
        let source = format!(
            "int main() {{ int numero: {declared_type} = 0; getline(&let numero); print(\"%d\", numero); }}"
        );
        assert_input_output(&source, text.as_bytes(), &text.replace('+', ""));
    }
}

// ====== test_typed_input_updates_value_used_in_calculation ====== //
#[test]
fn test_typed_input_updates_value_used_in_calculation() {
    let source = r#"int main() { int numero = 0; getline(&let numero); print("%d", numero * 2); }"#;
    assert_input_output(source, b"12\n", "24");
}

// ====== test_typed_input_resolves_innermost_variable ====== //
#[test]
fn test_typed_input_resolves_innermost_variable() {
    let source = r#"int numero = 1; int main() { int numero = 2;
        { int numero = 3; getline(&let numero); print("%d ", numero); }
        print("%d", numero); }"#;
    assert_input_output(source, b"42\n", "42 2");
}

// ====== test_typed_input_modifies_globals_and_parameter_copies ====== //
#[test]
fn test_typed_input_modifies_globals_and_parameter_copies() {
    let source = r#"int globale = 1;
        function void leggi(int numero) { getline(&let numero); print("%d ", numero); getline(&let globale); }
        int main() { int originale = 7; leggi(originale); print("%d %d", originale, globale); }"#;
    assert_input_output(source, b"20\n30\n", "20 7 30");
}

// ====== test_typed_input_reads_utf8_empty_and_unterminated_strings ====== //
#[test]
fn test_typed_input_reads_utf8_empty_and_unterminated_strings() {
    let source =
        r#"int main() { string nome = "prima"; getline(&let nome); print("[%s]", nome); }"#;
    for (input, expected) in [("\n", "[]"), ("città\r\n", "[città]"), ("Ada", "[Ada]")] {
        assert_input_output(source, input.as_bytes(), expected);
    }
}

// ====== test_typed_input_preserves_other_string_copies ====== //
#[test]
fn test_typed_input_preserves_other_string_copies() {
    let source = r#"int main() { string nome = "prima"; string copia = nome;
        getline(&let nome); print("%s %s", nome, copia); }"#;
    assert_input_output(source, b"dopo\n", "dopo prima");
}

// ====== test_typed_input_coexists_with_value_returning_getline ====== //
#[test]
fn test_typed_input_coexists_with_value_returning_getline() {
    let source = r#"int main() { int numero = 0; getline(& /* accesso */ let numero);
        string nome = getline(); print("%d %s", numero, nome); }"#;
    assert_input_output(source, b"42\nHPL\n", "42 HPL");
}

// ====== test_typed_input_releases_access_between_loop_iterations ====== //
#[test]
fn test_typed_input_releases_access_between_loop_iterations() {
    let source = r#"int main() { int numero = 0; for (int indice = 0; indice < 3; indice++) {
        getline(&let numero); let numero = numero + 1; print("%d ", numero); } }"#;
    assert_input_output(source, b"1\n2\n3\n", "2 3 4 ");
}
