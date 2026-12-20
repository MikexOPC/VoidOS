use super::assert_program_output;

// ====== test_runtime_short_circuits_logical_operators ====== //
#[test]
fn test_runtime_short_circuits_logical_operators() {
    let source = "function tocca(): bool { print(\"errore\"); return true; } int main() { bool primo = true || tocca(); bool secondo = false && tocca(); if (primo) { print(\"ok\"); } }";
    assert_program_output(source, "ok");
}

// ====== test_runtime_for_continue_runs_update ====== //
#[test]
fn test_runtime_for_continue_runs_update() {
    let source = "int main() { int somma = 0; for (int indice = 0; indice < 5; indice++) { if (indice == 2) { continue; } if (indice == 4) { break; } let somma = somma + indice; } print(\"%d\", somma); }";
    assert_program_output(source, "4");
}

// ====== test_runtime_while_continue_rechecks_condition ====== //
#[test]
fn test_runtime_while_continue_rechecks_condition() {
    let source = "int main() { int indice = 0; while (indice < 3) { indice++; if (indice == 2) { continue; } print(\"%d\", indice); } }";
    assert_program_output(source, "13");
}

// ====== test_runtime_break_exits_only_inner_loop ====== //
#[test]
fn test_runtime_break_exits_only_inner_loop() {
    let source = "int main() { for (int esterno = 0; esterno < 3; esterno++) { while (true) { print(\"%d\", esterno); break; } } }";
    assert_program_output(source, "012");
}

// ====== test_runtime_return_unwinds_loop_scopes ====== //
#[test]
fn test_runtime_return_unwinds_loop_scopes() {
    let source = "function primo(): int { for (int indice = 0; true; indice++) { { int numero = 7; return numero; } } } int main() { print(\"%d\", primo()); }";
    assert_program_output(source, "7");
}

// ====== test_runtime_restores_outer_for_variable ====== //
#[test]
fn test_runtime_restores_outer_for_variable() {
    let source = "int main() { int indice = 9; for (int indice = 0; indice < 2; indice++) {} print(\"%d\", indice); }";
    assert_program_output(source, "9");
}

// ====== test_runtime_skips_statements_after_return ====== //
#[test]
fn test_runtime_skips_statements_after_return() {
    let source = "function void saluta() { print(\"ok\"); return; print(\"errore\"); } int main() { saluta(); }";
    assert_program_output(source, "ok");
}
