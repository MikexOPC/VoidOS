mod classification;
mod expressions;
mod program;
mod scopes;
mod state;
mod statements;
mod support;
use super::IntermediateProgram;
use crate::diagnostics::{Diagnostic, ErrorKind, LoweringError, Span};
use crate::parser::ParseLimits;
use crate::semantic_analysis::{AnalysisReport, analyze_source};

const DEFAULT_MAXIMUM_NODES: usize = 100_000;
type LoweringResult<T> = Result<T, Diagnostic>;

#[derive(Clone, Copy, Debug)]
pub struct LoweringLimits {
    pub maximum_nodes: usize,
}

#[derive(Debug, PartialEq, Eq)]
pub struct LoweringReport {
    pub program: Option<IntermediateProgram>,
    pub diagnostics: Vec<Diagnostic>,
}

impl Default for LoweringLimits {
    // ====== default ====== //
    fn default() -> Self {
        Self {
            maximum_nodes: DEFAULT_MAXIMUM_NODES,
        }
    }
}

// ====== lower_source ====== //
pub fn lower_source(
    source: &str,
    parse_limits: ParseLimits,
    limits: LoweringLimits,
) -> LoweringReport {
    let analysis = analyze_source(source, parse_limits);
    lower_analysis(&analysis, parse_limits.maximum_errors, limits)
}

// ====== lower_analysis ====== //
pub(crate) fn lower_analysis(
    analysis: &AnalysisReport,
    maximum_errors: usize,
    limits: LoweringLimits,
) -> LoweringReport {
    if !analysis.diagnostics.is_empty() {
        return LoweringReport {
            program: None,
            diagnostics: analysis.diagnostics.clone(),
        };
    }
    let diagnostics = support::check_support(analysis, maximum_errors.max(1));
    if !diagnostics.is_empty() {
        return LoweringReport {
            program: None,
            diagnostics,
        };
    }
    let result = state::Builder::create_builder(analysis, limits)
        .and_then(|builder| builder.lower_program());
    create_report(result)
}

// ====== create_report ====== //
fn create_report(result: LoweringResult<IntermediateProgram>) -> LoweringReport {
    match result {
        Ok(program) => LoweringReport {
            program: Some(program),
            diagnostics: Vec::new(),
        },
        Err(error) => LoweringReport {
            program: None,
            diagnostics: vec![error],
        },
    }
}

// ====== create_error ====== //
fn create_error(error: LoweringError, span: Span) -> Diagnostic {
    Diagnostic::new(ErrorKind::Lowering(error), span)
}
