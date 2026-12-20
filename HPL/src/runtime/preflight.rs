use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind, Program, StatementKind};
use crate::diagnostics::{Diagnostic, ErrorKind, Position, RuntimeError, Span};
use crate::semantic_analysis::{AnalysisReport, ExpressionType};
use crate::standard_library::{FormatPart, parse_format};
use std::collections::BTreeMap;

pub(super) struct PreparedProgram<'program> {
    pub entry: usize,
    pub functions: BTreeMap<&'program str, usize>,
    pub formats: BTreeMap<ExpressionId, Vec<FormatPart>>,
}

// ====== prepare_execution ====== //
pub(super) fn prepare_execution(
    report: &AnalysisReport,
) -> Result<PreparedProgram<'_>, Diagnostic> {
    let entry = report
        .program
        .functions
        .iter()
        .position(|function| function.is_entry_point)
        .ok_or_else(|| create_error(RuntimeError::MissingMain, Span::point(Position::default())))?;
    check_declarations(report)?;
    let mut prepared = PreparedProgram {
        entry,
        functions: index_functions(report),
        formats: BTreeMap::new(),
    };
    for (identifier, expression) in report.program.expressions.iter().enumerate() {
        check_expression(report, identifier)?;
        if let ExpressionKind::Call { name, arguments } = &expression.kind
            && name == "print"
        {
            prepared.formats.insert(
                identifier,
                build_format(&report.program, arguments, expression.span)?,
            );
        }
    }
    Ok(prepared)
}

// ====== index_functions ====== //
fn index_functions(report: &AnalysisReport) -> BTreeMap<&str, usize> {
    report
        .program
        .functions
        .iter()
        .enumerate()
        .map(|(index, function)| (function.name.as_str(), index))
        .collect()
}

// ====== build_format ====== //
fn build_format(
    program: &Program,
    arguments: &[ExpressionId],
    span: Span,
) -> Result<Vec<FormatPart>, Diagnostic> {
    let Some(&format) = arguments.first() else {
        return Err(create_error(RuntimeError::Unsupported, span));
    };
    let ExpressionKind::RawString(raw) = &program.expressions[format].kind else {
        return Err(create_error(RuntimeError::Unsupported, span));
    };
    parse_format(raw).map_err(|error| Diagnostic::new(ErrorKind::Output(error), span))
}

// ====== check_declarations ====== //
fn check_declarations(report: &AnalysisReport) -> Result<(), Diagnostic> {
    for function in &report.program.functions {
        let result = ExpressionType::classify_declared_type(&function.return_type);
        if matches!(function.name.as_str(), "print" | "getline")
            || (!result.is_integer()
                && result != ExpressionType::Boolean
                && result != ExpressionType::String
                && result != ExpressionType::Void)
        {
            return Err(create_error(RuntimeError::Unsupported, function.span));
        }
        for parameter in &function.parameters {
            if !is_value_type(&parameter.declared_type) {
                return Err(create_error(RuntimeError::Unsupported, parameter.span));
            }
        }
    }
    for statement in &report.program.statements {
        if let StatementKind::Variable(binding) = &statement.kind
            && !is_value_type(&binding.declared_type)
        {
            return Err(create_error(RuntimeError::Unsupported, statement.span));
        }
    }
    Ok(())
}

// ====== check_expression ====== //
fn check_expression(report: &AnalysisReport, identifier: ExpressionId) -> Result<(), Diagnostic> {
    let expression = &report.program.expressions[identifier];
    if let ExpressionKind::Call { name, .. } = &expression.kind
        && matches!(name.as_str(), "main" | "float" | "double" | "bool")
    {
        return Err(create_error(RuntimeError::Unsupported, expression.span));
    }
    let kind = report.expression_types[identifier];
    if kind == ExpressionType::Unresolved
        || (kind == ExpressionType::NonBoolean
            && !matches!(expression.kind, ExpressionKind::RawString(_)))
    {
        return Err(create_error(RuntimeError::Unsupported, expression.span));
    }
    Ok(())
}

// ====== is_value_type ====== //
fn is_value_type(name: &str) -> bool {
    let kind = ExpressionType::classify_declared_type(name);
    kind.is_integer() || matches!(kind, ExpressionType::Boolean | ExpressionType::String)
}

// ====== create_error ====== //
fn create_error(kind: RuntimeError, span: Span) -> Diagnostic {
    Diagnostic::new(ErrorKind::Runtime(kind), span)
}
