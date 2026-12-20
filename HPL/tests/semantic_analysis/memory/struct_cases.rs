use language_compiler::diagnostics::SemanticError;
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

const POINT: &str = "struct Punto { int x; int y; } ";
const HOLDER: &str = "struct Contenitore { buffer dati; int conteggio; } ";

// ====== read_codes ====== //
fn read_codes(source: &str) -> Vec<&'static str> {
    check_source(source, ParseLimits::default())
        .iter()
        .map(|error| error.kind.describe_error().0)
        .collect()
}

// ====== read_marked_text ====== //
fn read_marked_text<'source>(source: &'source str, code: &str) -> &'source str {
    let diagnostics = check_source(source, ParseLimits::default());
    let diagnostic = diagnostics
        .iter()
        .find(|error| error.kind.describe_error().0 == code)
        .unwrap_or_else(|| panic!("{source}: {diagnostics:?}"));
    &source[diagnostic.span.start.byte_offset..diagnostic.span.end.byte_offset]
}

// ====== test_check_accepts_struct_construction_and_field_use ====== //
#[test]
fn test_check_accepts_struct_construction_and_field_use() {
    let source = format!(
        "{POINT}function somma(Punto p): int {{ return p.x + p.y; }} \
         int main() {{ Punto p = Punto(1, 2); let p.x = 5; int z = somma(p); return z; }}"
    );
    assert_eq!(read_codes(&source), Vec::<&str>::new());
}

// ====== test_check_accepts_nested_structs_and_borrowed_parameters ====== //
#[test]
fn test_check_accepts_nested_structs_and_borrowed_parameters() {
    let source = "struct Punto { int x; } struct Linea { Punto inizio; Punto fine; } \
        function void sposta(&let Linea l) { let l.fine.x = 3; } \
        function leggi(&Linea l): int { return l.fine.x; } \
        int main() { Linea l = Linea(Punto(1), Punto(2)); sposta(&let l); return leggi(&l); }";
    assert_eq!(read_codes(source), Vec::<&str>::new());
}

// ====== test_check_rejects_directly_recursive_struct ====== //
#[test]
fn test_check_rejects_directly_recursive_struct() {
    let source = "struct Nodo { int valore; Nodo successivo; } int main() { }";
    assert_eq!(read_marked_text(source, "E1101"), "Nodo successivo;");
}

// ====== test_check_rejects_indirectly_recursive_struct_once ====== //
#[test]
fn test_check_rejects_indirectly_recursive_struct_once() {
    let source = "struct A { B b; } struct B { A a; } int main() { }";
    assert_eq!(read_codes(source), vec!["E1101"]);
}

// ====== test_check_rejects_duplicate_struct_names_and_fields ====== //
#[test]
fn test_check_rejects_duplicate_struct_names_and_fields() {
    for (source, marked) in [
        (
            "struct P { int x; } struct P { int y; } int main() { }",
            "struct P { int y; }",
        ),
        ("struct P { int x; int x; } int main() { }", "int x;"),
        (
            "struct P { int x; } function void P() { } int main() { }",
            "struct P { int x; }",
        ),
        (
            "struct buffer_new { int x; } int main() { }",
            "struct buffer_new { int x; }",
        ),
    ] {
        let found = read_marked_text(source, "E1102");
        assert_eq!(found, marked, "{source}");
    }
}

// ====== test_check_rejects_unknown_field_in_read_assignment_and_borrow ====== //
#[test]
fn test_check_rejects_unknown_field_in_read_assignment_and_borrow() {
    for (body, marked) in [
        ("int z = p.z;", "p.z"),
        ("let p.z = 1;", "let p.z = 1;"),
        ("usa(&p.z);", "&p.z"),
        ("usa(&let p.z);", "&let p.z"),
    ] {
        let source = format!(
            "{POINT}function void usa(&Punto p) {{ }} int main() {{ Punto p = Punto(1, 2); {body} }}"
        );
        assert_eq!(read_marked_text(&source, "E1103"), marked, "{body}");
    }
}

// ====== test_check_rejects_field_access_on_non_struct ====== //
#[test]
fn test_check_rejects_field_access_on_non_struct() {
    let source = "int main() { int n = 0; int z = n.x; }";
    assert_eq!(read_marked_text(source, "E1103"), "n.x");
}

// ====== test_check_rejects_constructor_with_wrong_argument_count ====== //
#[test]
fn test_check_rejects_constructor_with_wrong_argument_count() {
    let source = format!("{POINT}int main() {{ Punto p = Punto(1); }}");
    assert_eq!(read_marked_text(&source, "E0214"), "Punto(1)");
    assert_eq!(read_codes(&source), vec!["E0214"]);
}

// ====== test_check_rejects_constructor_argument_of_wrong_type ====== //
#[test]
fn test_check_rejects_constructor_argument_of_wrong_type() {
    let source = format!("{POINT}int main() {{ Punto p = Punto(1, \"due\"); }}");
    assert_eq!(read_marked_text(&source, "E0215"), "\"due\"");
}

// ====== test_check_rejects_assigning_struct_of_other_type ====== //
#[test]
fn test_check_rejects_assigning_struct_of_other_type() {
    let source = format!("{POINT}struct Altro {{ int x; }} int main() {{ Punto p = Altro(1); }}");
    assert_eq!(read_marked_text(&source, "E0215"), "Altro(1)");
}

// ====== test_check_rejects_reading_non_copyable_field_by_value ====== //
#[test]
fn test_check_rejects_reading_non_copyable_field_by_value() {
    let source = format!(
        "{HOLDER}int main() {{ Contenitore c = Contenitore(buffer_new(4), 1); buffer b = c.dati; }}"
    );
    assert_eq!(read_marked_text(&source, "E1104"), "c.dati");
    assert_eq!(read_codes(&source), vec!["E1104"]);
}

// ====== test_check_accepts_borrowing_non_copyable_field ====== //
#[test]
fn test_check_accepts_borrowing_non_copyable_field() {
    let source = format!(
        "{HOLDER}int main() {{ Contenitore c = Contenitore(buffer_new(4), 1); \
         int n = buffer_len(&c.dati); buffer_set(&let c.dati, 0, 7); return n; }}"
    );
    assert_eq!(read_codes(&source), Vec::<&str>::new());
}

// ====== test_check_rejects_unknown_type_everywhere ====== //
#[test]
fn test_check_rejects_unknown_type_everywhere() {
    for (source, marked) in [
        ("int main() { Ignoto x = 1; }", "Ignoto x = 1;"),
        ("function void f(Ignoto x) { } int main() { }", "Ignoto x"),
        (
            "function f(): Ignoto { } int main() { }",
            "function f(): Ignoto { }",
        ),
        ("struct P { Ignoto x; } int main() { }", "Ignoto x;"),
    ] {
        assert_eq!(read_marked_text(source, "E1105"), marked, "{source}");
    }
}

// ====== test_check_rejects_non_copyable_struct_as_global ====== //
#[test]
fn test_check_rejects_non_copyable_struct_as_global() {
    let source = format!("{HOLDER}Contenitore c = Contenitore(buffer_new(1), 1); int main() {{ }}");
    assert_eq!(read_codes(&source), vec!["E1106"]);
}

// ====== test_check_accepts_copyable_struct_as_global ====== //
#[test]
fn test_check_accepts_copyable_struct_as_global() {
    let source = format!("{POINT}Punto origine = Punto(0, 0); int main() {{ return origine.x; }}");
    assert_eq!(read_codes(&source), Vec::<&str>::new());
}

// ====== test_check_derives_non_copyable_through_nested_struct ====== //
#[test]
fn test_check_derives_non_copyable_through_nested_struct() {
    let source = format!(
        "{HOLDER}struct Fuori {{ Contenitore dentro; }} \
         Fuori f = Fuori(Contenitore(buffer_new(1), 1)); int main() {{ }}"
    );
    assert_eq!(read_codes(&source), vec!["E1106"]);
}

// ====== test_check_rejects_borrow_conflict_on_same_struct_root ====== //
#[test]
fn test_check_rejects_borrow_conflict_on_same_struct_root() {
    let source = format!(
        "{POINT}function void due(&let Punto a, &Punto b) {{ }} \
         function void tre(&let int a, &int b) {{ }} int main() {{ Punto p = Punto(1, 2); due(&let p, &p); }}"
    );
    assert_eq!(read_marked_text(&source, "E1002"), "&p");
}

// ====== test_check_rejects_exclusive_field_borrow_with_value_read_in_same_call ====== //
#[test]
fn test_check_rejects_exclusive_field_borrow_with_value_read_in_same_call() {
    let source = format!(
        "{HOLDER}function void usa(&let buffer b, int n) {{ }} \
         int main() {{ Contenitore c = Contenitore(buffer_new(1), 1); usa(&let c.dati, c.conteggio); }}"
    );
    assert_eq!(read_marked_text(&source, "E1002"), "c.conteggio");
}

// ====== test_check_rejects_field_write_through_shared_reference ====== //
#[test]
fn test_check_rejects_field_write_through_shared_reference() {
    let source = format!("{POINT}function void f(&Punto p) {{ let p.x = 1; }} int main() {{ }}");
    assert_eq!(read_marked_text(&source, "E0206"), "let p.x = 1;");
}

// ====== test_check_rejects_field_write_on_const_struct ====== //
#[test]
fn test_check_rejects_field_write_on_const_struct() {
    let source = format!("{POINT}int main() {{ const Punto p = Punto(1, 2); let p.x = 3; }}");
    assert_eq!(read_marked_text(&source, "E0206"), "let p.x = 3;");
}

// ====== test_check_rejects_exclusive_field_borrow_on_const_struct ====== //
#[test]
fn test_check_rejects_exclusive_field_borrow_on_const_struct() {
    let source = format!(
        "{HOLDER}function void usa(&let buffer b) {{ }} \
         int main() {{ const Contenitore c = Contenitore(buffer_new(1), 1); usa(&let c.dati); }}"
    );
    assert_eq!(read_marked_text(&source, "E0206"), "&let c.dati");
}

// ====== test_check_rejects_operators_on_structs ====== //
#[test]
fn test_check_rejects_operators_on_structs() {
    for (body, code) in [
        ("bool igual = p == q;", "E0216"),
        ("p++;", "E0216"),
        ("if (p) { }", "E0207"),
        ("Punto m = -p;", "E0216"),
    ] {
        let source =
            format!("{POINT}int main() {{ Punto p = Punto(1, 2); Punto q = Punto(3, 4); {body} }}");
        assert!(read_codes(&source).contains(&code), "{body}");
    }
}

// ====== test_check_rejects_reference_parameter_of_integer_type ====== //
#[test]
fn test_check_rejects_reference_parameter_of_integer_type() {
    let source = format!("{POINT}function void f(&int numero) {{ }} int main() {{ }}");
    assert_eq!(read_codes(&source), vec!["E1008"]);
}

// ====== test_check_rejects_reference_as_value_after_field_access_of_struct ====== //
#[test]
fn test_check_rejects_struct_reference_used_as_value() {
    let source = format!("{POINT}function void f(&Punto p) {{ Punto q = p; }} int main() {{ }}");
    assert_eq!(read_codes(&source), vec!["E1004"]);
}

// ====== test_check_reports_each_struct_error_with_exact_message ====== //
#[test]
fn test_check_reports_each_struct_error_with_exact_message() {
    assert_eq!(
        SemanticError::RecursiveStruct.describe_error(),
        (
            "E1101",
            "La struct contiene sé stessa, direttamente o tramite altre struct.",
            "Rimuovi il campo ricorsivo: una struct ha dimensione finita."
        )
    );
    assert_eq!(
        SemanticError::StructNameOrFieldDuplicate.describe_error(),
        (
            "E1102",
            "Nome di struct o di campo già usato.",
            "Usa un nome diverso per ogni struct, funzione e campo della stessa struct."
        )
    );
    assert_eq!(
        SemanticError::UnknownField.describe_error(),
        (
            "E1103",
            "Il tipo non ha il campo indicato.",
            "Controlla il nome del campo nella dichiarazione della struct."
        )
    );
    assert_eq!(
        SemanticError::MoveOutOfField.describe_error(),
        (
            "E1104",
            "Un campo non copiabile non si può leggere per valore.",
            "Presta il campo con &nome.campo o &let nome.campo in una chiamata."
        )
    );
    assert_eq!(
        SemanticError::UnknownType.describe_error(),
        (
            "E1105",
            "Tipo sconosciuto.",
            "Usa un tipo primitivo oppure dichiara una struct con questo nome."
        )
    );
    assert_eq!(
        SemanticError::GlobalOwnedStruct.describe_error(),
        (
            "E1106",
            "Una struct non copiabile non può essere una variabile globale.",
            "Dichiara la variabile dentro una funzione e passala con & o &let."
        )
    );
}

// ====== test_run_never_executes_programs_with_structs_yet ====== //
#[test]
fn test_run_never_executes_programs_with_structs_yet() {
    let source = format!("{POINT}int main() {{ Punto p = Punto(1, 2); print(\"x\"); }}");
    let report = language_compiler::runtime::execute_source(
        &source,
        ParseLimits::default(),
        language_compiler::runtime::RuntimeLimits::default(),
    );
    assert!(report.output.is_empty());
    assert!(!report.diagnostics.is_empty());
}

// ====== test_check_handles_long_struct_chains_and_cycles_without_recursion ====== //
#[test]
fn test_check_handles_long_struct_chains_and_cycles_without_recursion() {
    let count = 5000;
    let mut chain = String::new();
    for index in 0..count {
        chain.push_str(&format!("struct S{index} {{ S{} campo; }}\n", index + 1));
    }
    chain.push_str(&format!("struct S{count} {{ S0 campo; }} int main() {{ }}"));
    let limits = ParseLimits {
        maximum_nodes: 1_000_000,
        ..ParseLimits::default()
    };
    let diagnostics = check_source(&chain, limits);
    let codes: Vec<_> = diagnostics
        .iter()
        .map(|error| error.kind.describe_error().0)
        .collect();
    assert!(codes.contains(&"E1101"), "{codes:?}");
    assert!(codes.iter().all(|code| matches!(*code, "E1101" | "E1107")));
}

// ====== build_struct_chain ====== //
fn build_struct_chain(levels: usize) -> String {
    let mut chain = String::from("struct S0 { int valore; }\n");
    for index in 1..levels {
        chain.push_str(&format!("struct S{index} {{ S{} campo; }}\n", index - 1));
    }
    chain.push_str("int main() { }");
    chain
}

// ====== test_check_limits_struct_nesting_depth ====== //
#[test]
fn test_check_limits_struct_nesting_depth() {
    let accepted = build_struct_chain(32);
    assert_eq!(read_codes(&accepted), Vec::<&str>::new());
    let rejected = build_struct_chain(33);
    assert_eq!(read_codes(&rejected), vec!["E1107"]);
    assert_eq!(
        SemanticError::StructNestingLimit.describe_error(),
        (
            "E1107",
            "Le struct sono annidate in profondità eccessiva (massimo 32 livelli).",
            "Riduci l'annidamento: raggruppa i campi in meno livelli di struct."
        )
    );
}

// ====== test_ir_and_flow_executors_execute_structs_with_the_same_exit_code ====== //
#[test]
fn test_ir_and_flow_executors_execute_structs_with_the_same_exit_code() {
    use language_compiler::runtime::{
        FlowExecutionLimits, IrExecutionLimits, execute_flow_source, execute_ir_source,
    };
    let source = format!("{POINT}int main() {{ Punto p = Punto(1, 2); return p.x; }}");
    let reports = [
        execute_ir_source(&source, IrExecutionLimits::default()),
        execute_flow_source(&source, FlowExecutionLimits::default()),
    ];
    for report in reports {
        assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
        assert_eq!(report.exit_code, 1);
    }
}
