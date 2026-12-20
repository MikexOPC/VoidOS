mod errors;
mod inference;
mod integer_kinds;
mod limits;
mod values;
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== assert_static_error ====== //
fn assert_static_error(source: &str, code: &str) {
    let diagnostics = check_source(source, ParseLimits::default());
    assert_eq!(diagnostics.len(), 1, "{source}: {diagnostics:?}");
    assert_eq!(diagnostics[0].kind.describe_error().0, code, "{source}");
}
