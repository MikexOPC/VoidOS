use super::fixture::{Fixture, assert_output};
use language_compiler::module_system::ProjectLimits;
mod reserved_names;

// ====== test_modules_reject_access_to_private_function ====== //
#[test]
fn test_modules_reject_access_to_private_function() {
    let fixture = Fixture::create_files(
        "private_function",
        &[
            (
                "main.hpl",
                "#use \"calcoli.hpl\";\nint main() { nascosta(); }",
            ),
            ("calcoli.hpl", "function void nascosta() {}"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(project.read_diagnostics().len(), 1);
    assert!(
        fixture
            .render_errors(&project)
            .contains("<project>/main.hpl:2:14: errore[E0213]")
    );
    assert!(!fixture.render_errors(&project).contains('@'));
}

// ====== test_modules_do_not_reexport_imported_functions ====== //
#[test]
fn test_modules_do_not_reexport_imported_functions() {
    let fixture = Fixture::create_files(
        "no_reexport",
        &[
            ("main.hpl", "#use \"ponte.hpl\"; int main() { nascosta(); }"),
            ("ponte.hpl", "#use \"base.hpl\";"),
            ("base.hpl", "public function void nascosta() {}"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert!(fixture.render_errors(&project).contains("errore[E0213]"));
}

// ====== test_modules_do_not_expose_private_globals ====== //
#[test]
fn test_modules_do_not_expose_private_globals() {
    let fixture = Fixture::create_files(
        "private_global",
        &[
            (
                "main.hpl",
                "#use \"calcoli.hpl\"; int main() { print(\"%d\", numero); }",
            ),
            ("calcoli.hpl", "int numero = 21;"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert!(fixture.render_errors(&project).contains("errore[E0204]"));
}

// ====== test_modules_keep_identical_private_names_distinct ====== //
#[test]
fn test_modules_keep_identical_private_names_distinct() {
    let fixture = Fixture::create_files(
        "private_names",
        &[
            (
                "main.hpl",
                "#use \"primo.hpl\"; #use \"secondo.hpl\"; int main() { print(\"%d %d\", primo(), secondo()); }",
            ),
            (
                "primo.hpl",
                "function base(): int { return 20; } public function primo(): int { return base(); }",
            ),
            (
                "secondo.hpl",
                "function base(): int { return 22; } public function secondo(): int { return base(); }",
            ),
        ],
    );
    assert_output(&fixture, "20 22");
}

// ====== test_modules_reject_conflicting_public_functions_even_when_unused ====== //
#[test]
fn test_modules_reject_conflicting_public_functions_even_when_unused() {
    let fixture = Fixture::create_files(
        "public_conflict",
        &[
            (
                "main.hpl",
                "#use \"primo.hpl\";\n#use \"secondo.hpl\";\nint main() {}",
            ),
            ("primo.hpl", "public function void doppio() {}"),
            ("secondo.hpl", "public function void doppio() {}"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert!(
        fixture
            .render_errors(&project)
            .starts_with("<project>/main.hpl:2:1: errore[E0809]")
    );
}

// ====== test_modules_reject_import_conflicting_with_local_function ====== //
#[test]
fn test_modules_reject_import_conflicting_with_local_function() {
    let fixture = Fixture::create_files(
        "local_conflict",
        &[
            (
                "main.hpl",
                "#use \"calcoli.hpl\"; function void doppio() {} int main() {}",
            ),
            ("calcoli.hpl", "public function void doppio() {}"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert!(fixture.render_errors(&project).contains("errore[E0809]"));
}

// ====== test_modules_share_public_struct_types_and_constructors ====== //
#[test]
fn test_modules_share_public_struct_types_and_constructors() {
    let fixture = Fixture::create_files(
        "public_struct",
        &[
            (
                "main.hpl",
                "#use \"geometria.hpl\";\nint main() { Punto p = Punto(1); return leggi(p); }",
            ),
            (
                "geometria.hpl",
                "public struct Punto { int x; }\npublic function leggi(Punto p): int { return p.x; }",
            ),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    assert_eq!(project.read_diagnostics().len(), 0);
}

// ====== test_modules_keep_same_named_structs_apart ====== //
#[test]
fn test_modules_keep_same_named_structs_apart() {
    let fixture = Fixture::create_files(
        "same_named_structs",
        &[
            (
                "main.hpl",
                "#use \"a.hpl\";\nstruct Punto { string nome; }\nint main() { Punto p = Punto(\"x\"); return misura(p); }",
            ),
            (
                "a.hpl",
                "struct Punto { int x; }\npublic function misura(Punto p): int { return p.x; }",
            ),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    let rendered = fixture.render_errors(&project);
    assert!(rendered.contains("main.hpl:3:"), "{rendered}");
    assert!(rendered.contains("errore[E0215]"), "{rendered}");
    assert!(!rendered.contains('@'), "{rendered}");
}

// ====== test_modules_hide_private_struct_types ====== //
#[test]
fn test_modules_hide_private_struct_types() {
    let fixture = Fixture::create_files(
        "private_struct",
        &[
            ("main.hpl", "#use \"a.hpl\";\nint main() { Segreto s = 1; }"),
            ("a.hpl", "struct Segreto { int x; }"),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    let rendered = fixture.render_errors(&project);
    assert!(
        rendered.contains("<project>/main.hpl:2:14: errore[E1105]"),
        "{rendered}"
    );
}
