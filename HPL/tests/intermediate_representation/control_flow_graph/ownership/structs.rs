use super::super::convert_source;
use super::super::handmade::{INTEGER, block, replace_main_graph_of, step, verify_error};
use super::{error_kind_of, lower_program};
use language_compiler::diagnostics::ControlFlowError;
use language_compiler::intermediate_representation::control_flow::{
    BorrowKind, ControlFlowLimits, StepKind, TerminatorKind, build_control_flow,
};
use language_compiler::intermediate_representation::{
    ExpressionKind, InstructionKind, PrimitiveType,
};

const MOVED: Option<ControlFlowError> = Some(ControlFlowError::UseAfterMove);
const DECLARATIONS: &str = "struct Punto { int x; int y; } struct Cont { buffer dati; int n; } \
    function void consuma(Cont c) { } function void leggi(&Cont c) { } function void scrivi(&let Cont c) { } ";

// ====== check_struct_main ====== //
fn check_struct_main(body: &str) -> Option<ControlFlowError> {
    let source = format!("{DECLARATIONS}int main() {{ {body} }}");
    let program = lower_program(&source);
    error_kind_of(build_control_flow(&program, ControlFlowLimits::default()).map(|_| ()))
}

// ====== test_flow_rejects_every_kind_of_use_after_moving_a_struct ====== //
#[test]
fn test_flow_rejects_every_kind_of_use_after_moving_a_struct() {
    for use_text in [
        "int n = c.n;",
        "leggi(&c);",
        "scrivi(&let c);",
        "consuma(c);",
        "Cont d = c;",
        "int n = buffer_len(&c.dati);",
        "buffer_set(&let c.dati, 0, u8(1));",
        "let c.n = 2;",
    ] {
        let body = format!("Cont c = Cont(buffer_new(1), 1); consuma(c); {use_text}");
        assert_eq!(check_struct_main(&body), MOVED, "{body}");
    }
}

// ====== test_flow_rejects_use_of_buffer_moved_into_a_constructor ====== //
#[test]
fn test_flow_rejects_use_of_buffer_moved_into_a_constructor() {
    let body = "buffer b = buffer_new(1); Cont c = Cont(b, 1); int n = buffer_len(&b);";
    assert_eq!(check_struct_main(body), MOVED);
}

// ====== test_flow_merges_struct_moves_from_branches ====== //
#[test]
fn test_flow_merges_struct_moves_from_branches() {
    let moved = "Cont c = Cont(buffer_new(1), 1); if (true) { consuma(c); } leggi(&c);";
    let reinitialized = "Cont c = Cont(buffer_new(1), 1); if (true) { consuma(c); let c = Cont(buffer_new(1), 1); } leggi(&c);";
    assert_eq!(check_struct_main(moved), MOVED);
    assert_eq!(check_struct_main(reinitialized), None);
}

// ====== test_flow_rejects_struct_moved_inside_a_loop ====== //
#[test]
fn test_flow_rejects_struct_moved_inside_a_loop() {
    let body = "Cont c = Cont(buffer_new(1), 1); while (true) { consuma(c); }";
    assert_eq!(check_struct_main(body), MOVED);
}

// ====== test_flow_allows_reinitializing_a_moved_struct ====== //
#[test]
fn test_flow_allows_reinitializing_a_moved_struct() {
    let body = "Cont c = Cont(buffer_new(1), 1); consuma(c); let c = Cont(buffer_new(2), 5); int n = c.n; consuma(c);";
    assert_eq!(check_struct_main(body), None);
}

// ====== test_flow_borrows_and_field_writes_never_move_a_struct ====== //
#[test]
fn test_flow_borrows_and_field_writes_never_move_a_struct() {
    let body = "Cont c = Cont(buffer_new(2), 1); leggi(&c); scrivi(&let c); buffer_set(&let c.dati, 0, u8(1)); \
        let c.n = 4; int n = c.n + buffer_len(&c.dati); consuma(c);";
    assert_eq!(check_struct_main(body), None);
}

// ====== test_flow_copies_copyable_structs_instead_of_moving ====== //
#[test]
fn test_flow_copies_copyable_structs_instead_of_moving() {
    let body = "Punto p = Punto(1, 2); Punto q = p; let q.x = 9; int z = p.x + q.y + p.y;";
    assert_eq!(check_struct_main(body), None);
    let (_, flow) = convert_source(&format!("{DECLARATIONS}int main() {{ {body} }}"));
    let has_move = flow.functions[3]
        .blocks
        .iter()
        .flat_map(|block| &block.steps)
        .any(|step| matches!(step.kind, StepKind::MoveBinding { .. }));
    assert!(!has_move);
}

// ====== test_lowering_describes_structs_and_field_places ====== //
#[test]
fn test_lowering_describes_structs_and_field_places() {
    let source = format!(
        "{DECLARATIONS}int main() {{ Cont c = Cont(buffer_new(1), 1); let c.n = 2; leggi(&c); int z = buffer_len(&c.dati); return c.n; }}"
    );
    let program = lower_program(&source);
    assert_eq!(program.structs.len(), 2);
    assert!(program.structs[0].is_copyable);
    assert!(!program.structs[1].is_copyable);
    assert_eq!(
        program.structs[1].fields[0].value_type,
        PrimitiveType::Buffer
    );
    assert!(program.expressions.iter().any(|expression| matches!(
        &expression.kind,
        ExpressionKind::Construct { struct_id: 1, fields } if fields.len() == 2
    )));
    assert!(program.expressions.iter().any(|expression| matches!(
        &expression.kind,
        ExpressionKind::SharedFieldBorrow { path, .. } if path == &[0]
    )));
    assert!(program.expressions.iter().any(|expression| matches!(
        &expression.kind,
        ExpressionKind::LoadField { path, .. } if path == &[1]
    )));
    assert!(program.instructions.iter().any(|instruction| matches!(
        &instruction.kind,
        InstructionKind::StoreField { path, .. } if path == &[1]
    )));
}

// ====== test_flow_converts_field_operations_to_dedicated_steps ====== //
#[test]
fn test_flow_converts_field_operations_to_dedicated_steps() {
    let source = format!(
        "{DECLARATIONS}int main() {{ Cont c = Cont(buffer_new(1), 1); let c.n = 2; int z = buffer_len(&c.dati); return c.n; }}"
    );
    let (_, flow) = convert_source(&source);
    let kinds: Vec<&StepKind> = flow.functions[3]
        .blocks
        .iter()
        .flat_map(|block| &block.steps)
        .map(|step| &step.kind)
        .collect();
    assert!(
        kinds
            .iter()
            .any(|kind| matches!(kind, StepKind::Construct { struct_id: 1, .. }))
    );
    assert!(
        kinds
            .iter()
            .any(|kind| matches!(kind, StepKind::StoreField { path, .. } if path == &[1]))
    );
    assert!(kinds.iter().any(|kind| matches!(
        kind,
        StepKind::BorrowField { path, kind: BorrowKind::Shared, .. } if path == &[0]
    )));
    assert!(
        kinds
            .iter()
            .any(|kind| matches!(kind, StepKind::LoadField { path, .. } if path == &[1]))
    );
}

const MAIN_WITH_STRUCT: &str = "struct Cont { buffer dati; int n; } \
    int main() { Cont c = Cont(buffer_new(1), 1); return 0; }";

// ====== verify_main_steps ====== //
fn verify_main_steps(temporaries: Vec<PrimitiveType>, kind: StepKind) -> ControlFlowError {
    let blocks = vec![block(vec![step(kind)], TerminatorKind::Return(None))];
    let case = replace_main_graph_of(MAIN_WITH_STRUCT, temporaries, blocks);
    verify_error(case, ControlFlowLimits::default())
}

// ====== test_flow_verifier_rejects_malformed_field_steps ====== //
#[test]
fn test_flow_verifier_rejects_malformed_field_steps() {
    let load = |path: Vec<usize>| StepKind::LoadField {
        target: 0,
        binding: 0,
        path,
    };
    let construct = |struct_id: usize| StepKind::Construct {
        target: 0,
        struct_id,
        fields: vec![],
    };
    let cases = [
        (
            vec![PrimitiveType::Buffer],
            load(vec![0]),
            ControlFlowError::TypeMismatch,
        ),
        (
            vec![INTEGER],
            load(vec![7]),
            ControlFlowError::InvalidReference,
        ),
        (
            vec![INTEGER],
            load(vec![]),
            ControlFlowError::InvalidReference,
        ),
        (
            vec![INTEGER],
            load(vec![1, 0]),
            ControlFlowError::TypeMismatch,
        ),
        (vec![INTEGER], construct(0), ControlFlowError::TypeMismatch),
        (
            vec![PrimitiveType::Struct(0)],
            construct(5),
            ControlFlowError::InvalidReference,
        ),
    ];
    for (temporaries, kind, expected) in cases {
        assert_eq!(verify_main_steps(temporaries, kind), expected);
    }
}
