mod declarations;
mod expressions;
mod state;
mod statements;
mod tokens;

use crate::abstract_syntax_tree::Program;
use crate::diagnostics::Diagnostic;
use crate::lexer::lex_source;
use crate::source_reader::SourceLimits;
use state::Parser;

const DEFAULT_MAXIMUM_DEPTH: usize = 32;
const DEFAULT_MAXIMUM_NODES: usize = 100_000;
const DEFAULT_MAXIMUM_ERRORS: usize = 20;
const HARD_MAXIMUM_DEPTH: usize = 64;

#[derive(Clone, Copy, Debug)]
pub struct ParseLimits {
    pub source: SourceLimits,
    pub maximum_depth: usize,
    pub maximum_nodes: usize,
    pub maximum_errors: usize,
}

impl Default for ParseLimits {
    // ====== default ====== //
    fn default() -> Self {
        Self {
            source: SourceLimits::default(),
            maximum_depth: DEFAULT_MAXIMUM_DEPTH,
            maximum_nodes: DEFAULT_MAXIMUM_NODES,
            maximum_errors: DEFAULT_MAXIMUM_ERRORS,
        }
    }
}

#[derive(Debug, PartialEq, Eq)]
pub struct ParseReport {
    pub program: Program,
    pub diagnostics: Vec<Diagnostic>,
}

// ====== parse_source ====== //
pub fn parse_source(source: &str, limits: ParseLimits) -> ParseReport {
    let lexical = lex_source(source, limits.source);
    if !lexical.diagnostics.is_empty() {
        return ParseReport {
            program: Program::default(),
            diagnostics: lexical.diagnostics,
        };
    }
    parse_tokens(source, &lexical.tokens, limits)
}

// ====== parse_tokens ====== //
pub(crate) fn parse_tokens(
    source: &str,
    tokens: &[crate::lexer::Token],
    limits: ParseLimits,
) -> ParseReport {
    let mut parser = Parser::new(source, tokens, limits);
    parser.parse_program();
    ParseReport {
        program: parser.program,
        diagnostics: parser.diagnostics,
    }
}
