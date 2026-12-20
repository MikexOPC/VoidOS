use super::assert_input_output;
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_strings_pass_through_parameters_and_results ====== //
#[test]
fn test_strings_pass_through_parameters_and_results() {
    let source = r#"function identita(string testo): string { return testo; }
        int main() { string nome = identita("Ada"); print("%s", nome); }"#;
    assert_input_output(source, b"", "Ada");
}

// ====== test_string_assignment_keeps_original_value ====== //
#[test]
fn test_string_assignment_keeps_original_value() {
    let source = r#"int main() { string originale = "Ada"; string copia = originale;
        let copia = "Berta"; print("%s %s", originale, copia); }"#;
    assert_input_output(source, b"", "Ada Berta");
}

// ====== test_string_equality_compares_contents ====== //
#[test]
fn test_string_equality_compares_contents() {
    let source = r#"int main() { string nome = getline();
        if (nome == "Ada" && nome != "Berta") { print("uguale"); } }"#;
    assert_input_output(source, b"Ada\n", "uguale");
}

// ====== test_string_comparison_does_not_normalize_unicode ====== //
#[test]
fn test_string_comparison_does_not_normalize_unicode() {
    let source = "int main() { if (\"é\" != \"e\u{301}\") { print(\"distinti\"); } }";
    assert_input_output(source, b"", "distinti");
}

// ====== test_string_globals_shadowing_and_const_are_supported ====== //
#[test]
fn test_string_globals_shadowing_and_const_are_supported() {
    let source = r#"const string nome = "globale";
        int main() { { string nome = "locale"; print("%s ", nome); } print("%s", nome); }"#;
    assert_input_output(source, b"", "locale globale");
}

// ====== test_string_type_errors_are_reported_before_execution ====== //
#[test]
fn test_string_type_errors_are_reported_before_execution() {
    for (statement, code) in [
        (r#"string nome = 10;"#, "E0215"),
        (r#"int numero = "testo";"#, "E0215"),
        (r#"string nome = "a" + "b";"#, "E0216"),
        (r#"bool confronto = "a" < "b";"#, "E0216"),
        (r#"bool confronto = "a" == 1;"#, "E0216"),
        (r#"int numero = -"a";"#, "E0216"),
        (r#"if ("a") {}"#, "E0207"),
        (r#"bool condizione = "a" && true;"#, "E0208"),
        (r#"string nome = "a"; nome++;"#, "E0216"),
        (r#"const string nome = "a"; let nome = "b";"#, "E0206"),
        (r#"print("%d", "a");"#, "E0304"),
        (r#"print("%s", 10);"#, "E0304"),
        (r#"getline(10);"#, "E0221"),
    ] {
        let source = format!("int main() {{ {statement} }}");
        let diagnostics = check_source(&source, ParseLimits::default());
        assert!(
            diagnostics
                .iter()
                .any(|error| error.kind.describe_error().0 == code),
            "{source}: {diagnostics:?}"
        );
    }
}

// ====== test_string_parameter_and_result_types_are_checked ====== //
#[test]
fn test_string_parameter_and_result_types_are_checked() {
    for source in [
        r#"function copia(string testo): string { return testo; } int main() { copia(1); }"#,
        r#"function copia(): string { return 1; } int main() {}"#,
        r#"function copia(): int { return "a"; } int main() {}"#,
    ] {
        let diagnostics = check_source(source, ParseLimits::default());
        assert!(
            diagnostics
                .iter()
                .any(|error| error.kind.describe_error().0 == "E0215")
        );
    }
}
