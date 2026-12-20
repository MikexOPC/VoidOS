use super::super::convert_source;
use language_compiler::diagnostics::{ControlFlowError, ErrorKind};
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowLimits, LastUse, find_last_binding_uses,
};

// ====== last_uses_of_main ====== //
fn last_uses_of_main(source: &str) -> Vec<LastUse> {
    let (program, flow) = convert_source(source);
    let main = program
        .functions
        .iter()
        .position(|function| function.is_entry_point)
        .expect("main presente");
    find_last_binding_uses(&program, &flow, main, ControlFlowLimits::default())
        .expect("analisi della durata")
}

// ====== test_flow_liveness_finds_last_use_of_each_binding_in_straight_line ====== //
#[test]
fn test_flow_liveness_finds_last_use_of_each_binding_in_straight_line() {
    let source = "int main() { int a = 1; int b = a + 1; print(\"%d\", b); }";
    let uses = last_uses_of_main(source);
    let expected = [
        LastUse {
            block: 0,
            step: 2,
            binding: 0,
        },
        LastUse {
            block: 0,
            step: 7,
            binding: 1,
        },
    ];
    assert_eq!(uses, expected);
}

// ====== test_flow_liveness_keeps_binding_alive_across_loop_back_edge ====== //
#[test]
fn test_flow_liveness_keeps_binding_alive_across_loop_back_edge() {
    let uses = last_uses_of_main("int main() { int i = 0; while (i < 3) { i++; } }");
    assert!(uses.is_empty());
}

// ====== test_flow_liveness_finds_use_after_loop ====== //
#[test]
fn test_flow_liveness_finds_use_after_loop() {
    let source = "int main() { int i = 0; while (i < 3) { i++; } print(\"%d\", i); }";
    let uses = last_uses_of_main(source);
    assert_eq!(uses.len(), 1);
    assert_eq!(uses[0].block, 3);
    assert_eq!(uses[0].binding, 0);
}

// ====== test_flow_liveness_treats_use_on_one_branch_as_live_before_the_branch ====== //
#[test]
fn test_flow_liveness_treats_use_on_one_branch_as_live_before_the_branch() {
    let source = "int main() { int a = 1; if (a == 1) { print(\"%d\", a); } else { } }";
    let uses = last_uses_of_main(source);
    assert_eq!(uses.len(), 1);
    assert_eq!(uses[0].block, 1);
}

// ====== test_flow_liveness_ignores_globals_and_overwritten_values ====== //
#[test]
fn test_flow_liveness_ignores_globals_and_overwritten_values() {
    let global = last_uses_of_main("int base = 3; int main() { print(\"%d\", base); }");
    assert!(global.is_empty());
    let source = "int main() { int a = 1; let a = 2; print(\"%d\", a); }";
    assert_eq!(last_uses_of_main(source).len(), 1);
}

// ====== test_flow_liveness_is_deterministic ====== //
#[test]
fn test_flow_liveness_is_deterministic() {
    let source = "int main() { int a = 1; for (int j = 0; j < 3 && a > 0; j++) { print(\"%d\", j); } print(\"%d\", a); }";
    assert_eq!(last_uses_of_main(source), last_uses_of_main(source));
}

// ====== test_flow_liveness_rejects_unknown_function ====== //
#[test]
fn test_flow_liveness_rejects_unknown_function() {
    let (program, flow) = convert_source("int main() {}");
    let error = find_last_binding_uses(&program, &flow, 99, ControlFlowLimits::default())
        .expect_err("funzione inesistente");
    assert_eq!(
        error.kind,
        ErrorKind::ControlFlow(ControlFlowError::InvalidReference)
    );
}
