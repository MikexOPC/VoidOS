use super::classification::{StructIndex, classify_declared_type, index_enums, index_structs};
use super::create_error;
use crate::abstract_syntax_tree::{ExpressionKind, Function, StatementKind};
use crate::diagnostics::{Diagnostic, LoweringError, Span};
use crate::intermediate_representation::PrimitiveType;
use crate::semantic_analysis::{AnalysisReport, ExpressionType};
use std::collections::BTreeSet;

struct SupportChecker<'analysis> {
    structs: StructIndex<'analysis>,
    enums: BTreeSet<&'analysis str>,
    diagnostics: Vec<Diagnostic>,
    maximum_errors: usize,
}

// ====== check_support ====== //
pub(super) fn check_support(analysis: &AnalysisReport, maximum_errors: usize) -> Vec<Diagnostic> {
    let mut checker = SupportChecker {
        structs: index_structs(analysis),
        enums: index_enums(analysis),
        diagnostics: Vec::new(),
        maximum_errors,
    };
    for function in &analysis.program.functions {
        checker.check_function(function);
    }
    for statement in &analysis.program.statements {
        if let StatementKind::Variable(binding) = &statement.kind {
            checker.check_binding_type(&binding.declared_type, statement.span);
        }
    }
    for declaration in &analysis.program.structs {
        for field in &declaration.fields {
            checker.check_binding_type(&field.declared_type, field.span);
        }
    }
    if checker.diagnostics.is_empty() {
        check_expressions(analysis, &mut checker.diagnostics, maximum_errors);
    }
    checker
        .diagnostics
        .sort_by_key(|diagnostic| diagnostic.span.start.byte_offset);
    checker.diagnostics
}

impl SupportChecker<'_> {
    // ====== check_function ====== //
    fn check_function(&mut self, function: &Function) {
        let result = classify_declared_type(
            &function.return_type,
            &self.structs,
            &self.enums,
            function.span,
        );
        if matches!(function.name.as_str(), "print" | "getline") || result.is_err() {
            report_unsupported(function.span, &mut self.diagnostics, self.maximum_errors);
        }
        for parameter in &function.parameters {
            self.check_binding_type(&parameter.declared_type, parameter.span);
        }
    }

    // ====== check_binding_type ====== //
    fn check_binding_type(&mut self, name: &str, span: Span) {
        let kind = classify_declared_type(name, &self.structs, &self.enums, span);
        if !kind.is_ok_and(|kind| kind != PrimitiveType::Void) {
            report_unsupported(span, &mut self.diagnostics, self.maximum_errors);
        }
    }
}

// ====== check_expressions ====== //
fn check_expressions(
    analysis: &AnalysisReport,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) {
    for (identifier, expression) in analysis.program.expressions.iter().enumerate() {
        let is_unsupported_call = matches!(&expression.kind, ExpressionKind::Call { name, .. }
            if matches!(name.as_str(), "main" | "bool"));
        if is_unsupported_call
            || matches!(
                analysis.expression_types[identifier],
                ExpressionType::Unresolved | ExpressionType::NonBoolean
            )
        {
            report_unsupported(expression.span, diagnostics, maximum_errors);
        }
    }
}

// ====== report_unsupported ====== //
fn report_unsupported(span: Span, diagnostics: &mut Vec<Diagnostic>, maximum_errors: usize) {
    if diagnostics.len() < maximum_errors {
        diagnostics.push(create_error(LoweringError::Unsupported, span));
    }
}
