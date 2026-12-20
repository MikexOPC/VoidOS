use super::{Loader, module_error};
use crate::diagnostics::ModuleError;
use crate::lexer::lex_source;
use crate::parser::{ParseReport, parse_tokens};

impl Loader {
    // ====== parse_module ====== //
    pub fn parse_module(&mut self, identifier: usize) -> ParseReport {
        let file = &self.loaded.sources.files[identifier];
        let lexical = lex_source(&file.text, self.limits.parsing.source);
        let token_count = self.total_tokens.checked_add(lexical.tokens.len());
        if token_count.is_none_or(|count| count > self.limits.maximum_tokens) {
            return create_resource_report();
        }
        self.total_tokens = token_count.unwrap_or(self.limits.maximum_tokens);
        if !lexical.diagnostics.is_empty() {
            return ParseReport {
                program: Default::default(),
                diagnostics: lexical.diagnostics,
            };
        }
        let report = parse_tokens(&file.text, &lexical.tokens, self.limits.parsing);
        let counts = [
            report.program.expressions.len(),
            report.program.statements.len(),
            report.program.functions.len(),
            report.program.imports.len(),
        ];
        let node_count = counts
            .into_iter()
            .try_fold(self.total_nodes, usize::checked_add);
        if node_count.is_none_or(|count| count > self.limits.maximum_nodes) {
            return create_resource_report();
        }
        self.total_nodes = node_count.unwrap_or(self.limits.maximum_nodes);
        report
    }
}

// ====== create_resource_report ====== //
fn create_resource_report() -> ParseReport {
    ParseReport {
        program: Default::default(),
        diagnostics: vec![module_error(
            ModuleError::ResourceLimit,
            super::super::initial_span(),
        )],
    }
}
