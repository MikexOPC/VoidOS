use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_typed_input_rejects_invalid_destinations ====== //
#[test]
fn test_typed_input_rejects_invalid_destinations() {
    for (statement, code) in [
        ("const int numero = 1; getline(&let numero);", "E0206"),
        ("getline(&let assente);", "E0204"),
        ("bool attivo = true; getline(&let attivo);", "E0222"),
        ("float numero = 1; getline(&let numero);", "E0222"),
        ("int numero = 0; getline(numero);", "E0221"),
        ("int numero = 0; getline(&numero);", "E0221"),
        ("getline(&let 10);", "E0115"),
        ("int numero = 0; getline(&let (numero + 1));", "E0115"),
        (
            "int numero = 0; getline(&let numero, &let numero);",
            "E0214",
        ),
        ("int numero;", "E0109"),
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

// ====== test_typed_input_access_cannot_be_passed_to_other_functions ====== //
#[test]
fn test_typed_input_access_cannot_be_passed_to_other_functions() {
    for call in [
        "leggi(&let numero)",
        "int(&let numero)",
        "parse_int(&let numero)",
        "print(\"%d\", &let numero)",
    ] {
        let source =
            format!("function void leggi(int copia) {{}} int main() {{ int numero = 0; {call}; }}");
        let diagnostics = check_source(&source, ParseLimits::default());
        assert!(
            diagnostics
                .iter()
                .any(|error| error.kind.describe_error().0 == "E0223"),
            "{diagnostics:?}"
        );
    }
}

// ====== test_typed_input_access_cannot_escape_or_form_an_expression ====== //
#[test]
fn test_typed_input_access_cannot_escape_or_form_an_expression() {
    for statement in [
        "int copia = &let numero;",
        "return &let numero;",
        "getline((&let numero));",
        "getline(&let numero + 1);",
    ] {
        let source = format!("int main() {{ int numero = 0; {statement} }}");
        assert!(!check_source(&source, ParseLimits::default()).is_empty());
    }
}

// ====== test_typed_input_void_result_cannot_be_used_as_a_value ====== //
#[test]
fn test_typed_input_void_result_cannot_be_used_as_a_value() {
    let source = "int main() { int numero = 0; int copia = getline(&let numero); }";
    let diagnostics = check_source(source, ParseLimits::default());
    assert_eq!(diagnostics.len(), 1, "{diagnostics:?}");
    assert_eq!(diagnostics[0].kind.describe_error().0, "E0218");
}

// ====== test_typed_input_check_never_reads_input ====== //
#[test]
fn test_typed_input_check_never_reads_input() {
    let source = "int main() { int numero = 0; getline(&let numero); }";
    assert!(check_source(source, ParseLimits::default()).is_empty());
}

// ====== test_typed_input_unknown_destination_does_not_cascade ====== //
#[test]
fn test_typed_input_unknown_destination_does_not_cascade() {
    let diagnostics = check_source(
        "int main() { getline(&let assente); }",
        ParseLimits::default(),
    );
    assert_eq!(diagnostics.len(), 1);
    assert_eq!(diagnostics[0].kind.describe_error().0, "E0204");
}
