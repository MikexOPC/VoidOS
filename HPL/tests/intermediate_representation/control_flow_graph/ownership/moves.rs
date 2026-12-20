use super::{check_main, error_kind_of};
use language_compiler::diagnostics::ControlFlowError;

const MOVED: Option<ControlFlowError> = Some(ControlFlowError::UseAfterMove);

// ====== test_flow_reports_use_after_move_with_the_span_of_the_use ====== //
#[test]
fn test_flow_reports_use_after_move_with_the_span_of_the_use() {
    let body = "buffer a = buffer_new(2); buffer b = a; int n = buffer_len(&a);";
    let error = check_main(body).expect_err("uso dopo lo spostamento");
    assert_eq!(error.kind.describe_error().0, "E1001");
    let source = format!("{}int main() {{ {body} }}", super::DECLARATIONS);
    let span = error.span;
    assert_eq!(&source[span.start.byte_offset..span.end.byte_offset], "&a");
}

// ====== test_flow_rejects_every_kind_of_use_after_move ====== //
#[test]
fn test_flow_rejects_every_kind_of_use_after_move() {
    for use_text in [
        "int n = buffer_len(&a);",
        "scrivi(&let a);",
        "consuma(a);",
        "buffer c = a;",
        "buffer c = buffer_copy(&a);",
    ] {
        let body = format!("buffer a = buffer_new(1); consuma(a); {use_text}");
        assert_eq!(error_kind_of(check_main(&body)), MOVED, "{body}");
    }
}

// ====== test_flow_allows_reinitialization_after_move ====== //
#[test]
fn test_flow_allows_reinitialization_after_move() {
    let body = "buffer a = buffer_new(1); consuma(a); let a = buffer_new(3); int n = buffer_len(&a); consuma(a);";
    assert_eq!(error_kind_of(check_main(body)), None);
}

// ====== test_flow_borrows_never_move ====== //
#[test]
fn test_flow_borrows_never_move() {
    let body = "buffer a = buffer_new(2); leggi(&a); scrivi(&let a); leggi(&a); int n = buffer_len(&a); buffer_set(&let a, 0, u8(1)); consuma(a);";
    assert_eq!(error_kind_of(check_main(body)), None);
}

// ====== test_flow_merges_moves_from_branches ====== //
#[test]
fn test_flow_merges_moves_from_branches() {
    let cases = [
        (
            "buffer a = buffer_new(1); if (true) { consuma(a); } leggi(&a);",
            MOVED,
        ),
        (
            "buffer a = buffer_new(1); if (true) { } else { consuma(a); } leggi(&a);",
            MOVED,
        ),
        (
            "buffer a = buffer_new(1); if (true) { consuma(a); } else { consuma(a); } leggi(&a);",
            MOVED,
        ),
        (
            "buffer a = buffer_new(1); if (true) { leggi(&a); } else { leggi(&a); } consuma(a);",
            None,
        ),
        (
            "buffer a = buffer_new(1); if (true) { consuma(a); let a = buffer_new(1); } leggi(&a);",
            None,
        ),
    ];
    for (body, expected) in cases {
        assert_eq!(error_kind_of(check_main(body)), expected, "{body}");
    }
}

// ====== test_flow_rejects_moves_inside_loops_of_outer_variables ====== //
#[test]
fn test_flow_rejects_moves_inside_loops_of_outer_variables() {
    for body in [
        "buffer a = buffer_new(1); while (true) { consuma(a); }",
        "buffer a = buffer_new(1); for (int i = 0; i < 3; i++) { consuma(a); }",
    ] {
        assert_eq!(error_kind_of(check_main(body)), MOVED, "{body}");
    }
    let fresh = "for (int i = 0; i < 3; i++) { buffer a = buffer_new(1); consuma(a); }";
    assert_eq!(error_kind_of(check_main(fresh)), None);
    let reinitialized = "buffer a = buffer_new(1); for (int i = 0; i < 3; i++) { consuma(a); let a = buffer_new(1); }";
    assert_eq!(error_kind_of(check_main(reinitialized)), None);
}

// ====== test_flow_keeps_shadowed_buffers_independent ====== //
#[test]
fn test_flow_keeps_shadowed_buffers_independent() {
    let body = "buffer a = buffer_new(1); { buffer a = buffer_new(2); consuma(a); } leggi(&a);";
    assert_eq!(error_kind_of(check_main(body)), None);
}

// ====== test_flow_forwards_reference_parameters_without_moving ====== //
#[test]
fn test_flow_forwards_reference_parameters_without_moving() {
    let source = "function void riempi(&let buffer dati) { buffer_set(dati, 0, u8(1)); buffer_set(dati, 1, u8(2)); int n = buffer_len(dati); } int main() { buffer a = buffer_new(2); riempi(&let a); riempi(&let a); }";
    let program = super::super::lower_program(source);
    let result = language_compiler::intermediate_representation::control_flow::build_control_flow(
        &program,
        language_compiler::intermediate_representation::control_flow::ControlFlowLimits::default(),
    );
    assert!(result.is_ok(), "{result:?}");
}

// ====== test_flow_moves_value_into_return_and_parameters ====== //
#[test]
fn test_flow_moves_value_into_return_and_parameters() {
    let source = "function void consuma(buffer dati) { } function crea(int n): buffer { buffer fatto = buffer_new(n); return fatto; } function passa(buffer dati): buffer { return dati; } int main() { buffer a = crea(2); buffer b = passa(a); consuma(b); }";
    let program = super::super::lower_program(source);
    let result = language_compiler::intermediate_representation::control_flow::build_control_flow(
        &program,
        language_compiler::intermediate_representation::control_flow::ControlFlowLimits::default(),
    );
    assert!(result.is_ok(), "{result:?}");
}

// ====== test_flow_use_after_move_message_is_exact ====== //
#[test]
fn test_flow_use_after_move_message_is_exact() {
    assert_eq!(
        ControlFlowError::UseAfterMove.describe_error(),
        (
            "E1001",
            "Il valore è stato spostato e non è più disponibile.",
            "Usa buffer_copy(&nome) prima di spostarlo oppure assegna di nuovo la variabile con let."
        )
    );
}
