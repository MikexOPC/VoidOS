use language_compiler::diagnostics::Diagnostic;
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== codes_of ====== //
fn codes_of(diagnostics: &[Diagnostic]) -> Vec<&'static str> {
    diagnostics
        .iter()
        .map(|error| error.kind.describe_error().0)
        .collect()
}

// ====== check_main ====== //
fn check_main(body: &str) -> Vec<Diagnostic> {
    check_source(&format!("int main() {{ {body} }}"), ParseLimits::default())
}

// ====== test_check_accepts_the_buffer_specification_example ====== //
#[test]
fn test_check_accepts_the_buffer_specification_example() {
    let source = "function void riempi(&let buffer dati, int valore: u8) { for (int indice = 0; indice < buffer_len(dati); indice++) { buffer_set(dati, indice, valore); } } function somma(&buffer dati): int { int totale = 0; for (int indice = 0; indice < buffer_len(dati); indice++) { let totale = totale + i32(buffer_get(dati, indice)); } return totale; } int main() { buffer parole = buffer_new(4); riempi(&let parole, u8(7)); print(\"%d\\n\", somma(&parole)); buffer altra = buffer_copy(&parole); buffer spostata = parole; }";
    let diagnostics = check_source(source, ParseLimits::default());
    assert!(diagnostics.is_empty(), "{diagnostics:?}");
}

// ====== test_check_types_buffer_operations ====== //
#[test]
fn test_check_types_buffer_operations() {
    let valid = "buffer dati = buffer_new(2); int lunghezza = buffer_len(&dati); int byte: u8 = buffer_get(&dati, 0); buffer_set(&let dati, 1, u8(9)); buffer copia = buffer_copy(&dati);";
    assert!(check_main(valid).is_empty());
    for body in [
        "buffer dati = buffer_new(\"due\");",
        "int numero = buffer_new(2);",
        "buffer dati = 3;",
        "buffer dati = buffer_new(2); int numero = buffer_get(&dati, 0);",
        "buffer dati = buffer_new(2); bool vuoto = buffer_len(&dati);",
    ] {
        assert!(codes_of(&check_main(body)).contains(&"E0215"), "{body}");
    }
}

// ====== test_check_checks_byte_range_of_buffer_literals ====== //
#[test]
fn test_check_checks_byte_range_of_buffer_literals() {
    let body = "buffer dati = buffer_new(2); buffer_set(&let dati, 0, 300);";
    assert!(!check_main(body).is_empty());
    assert!(check_main("buffer dati = buffer_new(2); buffer_set(&let dati, 0, 255);").is_empty());
}

// ====== test_check_counts_buffer_operation_arguments ====== //
#[test]
fn test_check_counts_buffer_operation_arguments() {
    for body in [
        "buffer dati = buffer_new();",
        "buffer dati = buffer_new(1, 2);",
        "buffer dati = buffer_new(1); int n = buffer_len();",
        "buffer dati = buffer_new(1); buffer_set(&let dati, 0);",
    ] {
        assert!(!check_main(body).is_empty(), "{body}");
    }
}

// ====== test_check_reserves_buffer_operation_names ====== //
#[test]
fn test_check_reserves_buffer_operation_names() {
    for name in [
        "buffer_new",
        "buffer_len",
        "buffer_get",
        "buffer_set",
        "buffer_copy",
    ] {
        let source = format!("function void {name}() {{ }} int main() {{ }}");
        let diagnostics = check_source(&source, ParseLimits::default());
        assert_eq!(codes_of(&diagnostics), ["E0225"], "{source}");
    }
}

// ====== test_check_rejects_buffer_globals ====== //
#[test]
fn test_check_rejects_buffer_globals() {
    let source = "buffer dati = buffer_new(1); int main() { }";
    let diagnostics = check_source(source, ParseLimits::default());
    assert_eq!(codes_of(&diagnostics), ["E1005"]);
    let span = diagnostics[0].span;
    assert_eq!(
        &source[span.start.byte_offset..span.end.byte_offset],
        "buffer dati = buffer_new(1);"
    );
}

// ====== test_check_rejects_exclusive_borrow_of_const_buffer ====== //
#[test]
fn test_check_rejects_exclusive_borrow_of_const_buffer() {
    let body = "const buffer fisso = buffer_new(1); buffer_set(&let fisso, 0, u8(1)); int n = buffer_len(&fisso);";
    assert_eq!(codes_of(&check_main(body)), ["E0206"]);
}

// ====== test_check_rejects_operators_on_buffers ====== //
#[test]
fn test_check_rejects_operators_on_buffers() {
    for body in [
        "buffer a = buffer_new(1); buffer b = buffer_new(1); bool uguali = a == b;",
        "buffer a = buffer_new(1); buffer b = a + a;",
        "buffer a = buffer_new(1); if (a) { }",
        "buffer a = buffer_new(1); a++;",
    ] {
        assert!(!check_main(body).is_empty(), "{body}");
    }
}

// ====== test_check_moves_and_returns_buffers_by_value ====== //
#[test]
fn test_check_moves_and_returns_buffers_by_value() {
    let source = "function crea(int dimensione): buffer { return buffer_new(dimensione); } function consuma(buffer dati): int { return buffer_len(&dati); } int main() { buffer a = crea(3); int n = consuma(a); let a = crea(1); }";
    let diagnostics = check_source(source, ParseLimits::default());
    assert!(diagnostics.is_empty(), "{diagnostics:?}");
}

// ====== test_run_rejects_buffers_in_the_ast_interpreter_only ====== //
#[test]
fn test_run_rejects_buffers_in_the_ast_interpreter_only() {
    let source = "int main() { buffer dati = buffer_new(1); print(\"x\"); }";
    let report = language_compiler::runtime::execute_source(
        source,
        ParseLimits::default(),
        language_compiler::runtime::RuntimeLimits::default(),
    );
    assert!(report.output.is_empty());
    assert!(!report.diagnostics.is_empty());
    let flow = language_compiler::runtime::execute_flow_source(
        source,
        language_compiler::runtime::FlowExecutionLimits::default(),
    );
    assert_eq!(flow.output, "x");
    assert!(flow.diagnostics.is_empty(), "{:?}", flow.diagnostics);
}
