use super::super::fixture::Fixture;
use language_compiler::diagnostics::{ErrorKind, ModuleError};
use language_compiler::lexer::lex_source;
use language_compiler::module_system::ProjectLimits;
use language_compiler::parser::parse_source;

const MAIN_SOURCE: &str = "#use \"base.hpl\"; int main() {}";
const BASE_SOURCE: &str = "public function void prova() {}";

// ====== create_quota_fixture ====== //
fn create_quota_fixture(name: &str) -> Fixture {
    Fixture::create_files(
        name,
        &[("main.hpl", MAIN_SOURCE), ("base.hpl", BASE_SOURCE)],
    )
}

// ====== assert_resource_error ====== //
fn assert_resource_error(fixture: &Fixture, limits: ProjectLimits) {
    let project = fixture.load_program(limits);
    assert_eq!(
        project.read_diagnostics()[0].kind,
        ErrorKind::Module(ModuleError::ResourceLimit)
    );
}

// ====== test_modules_enforce_total_source_byte_limit ====== //
#[test]
fn test_modules_enforce_total_source_byte_limit() {
    let fixture = create_quota_fixture("byte_limit");
    let maximum_bytes = MAIN_SOURCE.len() + BASE_SOURCE.len();
    let limits = ProjectLimits {
        maximum_bytes,
        ..ProjectLimits::default()
    };
    assert!(fixture.load_program(limits).read_diagnostics().is_empty());
    assert_resource_error(
        &fixture,
        ProjectLimits {
            maximum_bytes: maximum_bytes - 1,
            ..limits
        },
    );
}

// ====== test_modules_enforce_total_token_limit ====== //
#[test]
fn test_modules_enforce_total_token_limit() {
    let fixture = create_quota_fixture("token_limit");
    let parsing = ProjectLimits::default().parsing;
    let maximum_tokens = [MAIN_SOURCE, BASE_SOURCE]
        .iter()
        .map(|source| lex_source(source, parsing.source).tokens.len())
        .sum::<usize>();
    let limits = ProjectLimits {
        maximum_tokens,
        ..ProjectLimits::default()
    };
    assert!(fixture.load_program(limits).read_diagnostics().is_empty());
    assert_resource_error(
        &fixture,
        ProjectLimits {
            maximum_tokens: maximum_tokens - 1,
            ..limits
        },
    );
}

// ====== count_nodes ====== //
fn count_nodes(source: &str) -> usize {
    let program = parse_source(source, ProjectLimits::default().parsing).program;
    program.imports.len()
        + program.functions.len()
        + program.statements.len()
        + program.expressions.len()
}

// ====== test_modules_enforce_total_node_limit ====== //
#[test]
fn test_modules_enforce_total_node_limit() {
    let fixture = create_quota_fixture("node_limit");
    let maximum_nodes = count_nodes(MAIN_SOURCE) + count_nodes(BASE_SOURCE);
    let limits = ProjectLimits {
        maximum_nodes,
        ..ProjectLimits::default()
    };
    assert!(fixture.load_program(limits).read_diagnostics().is_empty());
    assert_resource_error(
        &fixture,
        ProjectLimits {
            maximum_nodes: maximum_nodes - 1,
            ..limits
        },
    );
}
