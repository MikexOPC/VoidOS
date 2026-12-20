use super::super::fixture::Fixture;
use language_compiler::module_system::ProjectLimits;

// ====== test_modules_preserve_duplicate_and_reserved_function_checks ====== //
#[test]
fn test_modules_preserve_duplicate_and_reserved_function_checks() {
    for (name, source, code) in [
        (
            "duplicate",
            "function void uguale() {} function void uguale() {}",
            "E0212",
        ),
        (
            "reserved_conversion",
            "public function i16(): int { return 0; }",
            "E0219",
        ),
        (
            "reserved_parser",
            "public function parse_int(): int { return 0; }",
            "E0220",
        ),
    ] {
        let fixture = Fixture::create_files(
            name,
            &[
                ("main.hpl", "#use \"calcoli.hpl\"; int main() {}"),
                ("calcoli.hpl", source),
            ],
        );
        let project = fixture.load_program(ProjectLimits::default());
        assert!(fixture.render_errors(&project).contains(code));
    }
}
