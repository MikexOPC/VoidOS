use super::super::fixture::{Fixture, compare_execution};
use language_compiler::module_system::ProjectLimits;
use language_compiler::runtime::RuntimeLimits;

// ====== test_modules_share_runtime_instruction_budget ====== //
#[test]
fn test_modules_share_runtime_instruction_budget() {
    let fixture = Fixture::create_files(
        "runtime_limits",
        &[
            ("main.hpl", "#use \"base.hpl\"; int main() { ripeti(); }"),
            (
                "base.hpl",
                "public function void ripeti() { while (true) {} }",
            ),
        ],
    );
    let project = fixture.load_program(ProjectLimits::default());
    let observation = compare_execution(
        &project,
        b"",
        RuntimeLimits {
            maximum_steps: 100,
            ..RuntimeLimits::default()
        },
    );
    assert_eq!(
        observation.report.diagnostics[0].kind.describe_error().0,
        "E0405"
    );
    assert!(
        project
            .render_error(&observation.report.diagnostics[0])
            .contains("base.hpl:")
    );
}
