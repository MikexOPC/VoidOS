use super::super::fixture::{Fixture, assert_output, compare_execution};
use language_compiler::module_system::ProjectLimits;
use language_compiler::runtime::RuntimeLimits;

// ====== test_modules_preserve_else_branches_negation_and_wide_integer_results ====== //
#[test]
fn test_modules_preserve_else_branches_negation_and_wide_integer_results() {
    let fixture = Fixture::create_files(
        "wide_results",
        &[
            (
                "main.hpl",
                "#use \"base.hpl\"; int main() { print(\"%d %d %s\", valore(i64(-32768)), valore(1), testo(true)); }",
            ),
            (
                "base.hpl",
                "public function valore(int numero: i64): i64 { if (numero < 0) { return -numero; } else { return i64(2); } } public function testo(bool scelta): string { if (scelta) { return \"caffè\"; } else { return \"no\"; } }",
            ),
        ],
    );
    assert_output(&fixture, "32768 2 caffè");
}

// ====== test_modules_preserve_typed_input_and_string_equality ====== //
#[test]
fn test_modules_preserve_typed_input_and_string_equality() {
    let fixture = Fixture::create_files(
        "input",
        &[
            (
                "main.hpl",
                "#use \"input.hpl\"; int main() { print(\"%d\", leggi()); }",
            ),
            (
                "input.hpl",
                "int numero = 0; public function leggi(): int { string testo = getline(); if (testo == \"ciao\") { print(\"Numero? \"); getline(&let numero); } return numero * 2; }",
            ),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    let observed = compare_execution(&project, b"ciao\n21\n", RuntimeLimits::default());
    assert!(observed.report.diagnostics.is_empty());
    assert_eq!(observed.report.output, "Numero? 42");
    assert_eq!(observed.consumed, 8);
}

// ====== test_modules_preserve_short_circuit_and_argument_order ====== //
#[test]
fn test_modules_preserve_short_circuit_and_argument_order() {
    let fixture = Fixture::create_files(
        "evaluation_order",
        &[
            (
                "main.hpl",
                "#use \"calcoli.hpl\"; int main() { if (true || effetto()) { print(\"%d\", somma(prossimo(), prossimo())); } }",
            ),
            (
                "calcoli.hpl",
                "int numero = 0; public function prossimo(): int { numero++; return numero; } public function somma(int primo, int secondo): int { return primo * 10 + secondo; } public function effetto(): bool { print(\"errore\"); return true; }",
            ),
        ],
    );
    assert_output(&fixture, "12");
}
