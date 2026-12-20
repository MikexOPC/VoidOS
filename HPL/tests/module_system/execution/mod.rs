use super::fixture::{Fixture, assert_output};
mod input_output;

// ====== test_modules_execute_private_helpers_and_definition_globals ====== //
#[test]
fn test_modules_execute_private_helpers_and_definition_globals() {
    let fixture = Fixture::create_files(
        "definition_scope",
        &[
            (
                "main.hpl",
                "#use \"calcoli.hpl\"; int numero = 90; int main() { int numero = 100; print(\"%d %d\", risultato(), numero); }",
            ),
            (
                "calcoli.hpl",
                "int numero = 20; function privato(): int { return numero; } public function risultato(): int { let numero = privato() + 1; return numero; }",
            ),
        ],
    );
    assert_output(&fixture, "21 100");
}

// ====== test_modules_initialize_shared_dependency_once_in_depth_first_order ====== //
#[test]
fn test_modules_initialize_shared_dependency_once_in_depth_first_order() {
    let fixture = Fixture::create_files(
        "diamond",
        &[
            (
                "main.hpl",
                "#use \"sinistra.hpl\"; #use \"destra.hpl\"; function inizio(): int { print(\"M\"); return 0; } int numero = inizio(); int main() { print(\"%d\", somma() + leggi()); }",
            ),
            (
                "sinistra.hpl",
                "#use \"comune.hpl\"; function inizio(): int { print(\"S\"); return 0; } int numero = inizio(); public function somma(): int { return prossimo(); }",
            ),
            (
                "destra.hpl",
                "#use \"comune.hpl\"; function inizio(): int { print(\"D\"); return 0; } int numero = inizio(); public function leggi(): int { return prossimo(); }",
            ),
            (
                "comune.hpl",
                "function inizio(): int { print(\"C\"); return 0; } int numero = inizio(); public function prossimo(): int { numero++; return numero; }",
            ),
        ],
    );
    assert_output(&fixture, "CSDM3");
}

// ====== test_modules_deduplicate_equivalent_import_paths ====== //
#[test]
fn test_modules_deduplicate_equivalent_import_paths() {
    let fixture = Fixture::create_files(
        "repeated",
        &[
            (
                "main.hpl",
                "#use \"calcoli.hpl\"; #use \"./calcoli.hpl\"; int main() { print(\"%d\", prossimo()); }",
            ),
            (
                "calcoli.hpl",
                "int numero = 0; public function prossimo(): int { numero++; return numero; }",
            ),
        ],
    );
    assert_output(&fixture, "1");
}

// ====== test_modules_resolve_nested_paths_from_importing_file ====== //
#[test]
fn test_modules_resolve_nested_paths_from_importing_file() {
    let fixture = Fixture::create_files(
        "nested",
        &[
            (
                "main.hpl",
                "#use \"libreria/calcoli.hpl\"; int main() { print(\"%d\", risultato()); }",
            ),
            (
                "libreria/calcoli.hpl",
                "#use \"interno.hpl\"; public function risultato(): int { return base(); }",
            ),
            (
                "libreria/interno.hpl",
                "public function base(): int { return 42; }",
            ),
            ("interno.hpl", "input non valido che non deve essere letto"),
        ],
    );
    assert_output(&fixture, "42");
}

// ====== test_modules_execute_recursive_functions_and_control_flow ====== //
#[test]
fn test_modules_execute_recursive_functions_and_control_flow() {
    let fixture = Fixture::create_files(
        "recursion",
        &[
            (
                "main.hpl",
                "#use \"calcoli.hpl\"; int main() { print(\"%d %d\", fattoriale(5), ciclo()); }",
            ),
            (
                "calcoli.hpl",
                "public function fattoriale(int numero): int { if (numero <= 1) { return 1; } return numero * fattoriale(numero - 1); } public function ciclo(): int { int somma = 0; for (int indice = 0; indice < 6; indice++) { if (indice == 1) { continue; } if (indice == 5) { break; } let somma = somma + indice; } while (somma < 10) { somma++; } return somma; }",
            ),
        ],
    );
    assert_output(&fixture, "120 10");
}
