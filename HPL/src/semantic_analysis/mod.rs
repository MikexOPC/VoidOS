mod buffer_operations;
mod declarations;
mod names;
mod output_validation;
mod return_paths;
use crate::abstract_syntax_tree::Program;
use crate::diagnostics::{Diagnostic, ErrorKind, ModuleError, SemanticError};
use crate::parser::{ParseLimits, parse_source};
use declarations::{build_struct_table, check_function_body, check_function_calls};
use names::check_names_and_conditions;
pub use names::{ArrayElementType, EnumId, ExpressionType, MAXIMUM_ARRAY_LENGTH, StructId};
use output_validation::check_output;
use return_paths::check_return_paths;

#[derive(Debug)]
pub struct AnalysisReport {
    pub program: Program,
    pub expression_types: Vec<ExpressionType>,
    pub copyable_structs: Vec<bool>,
    pub diagnostics: Vec<Diagnostic>,
}

// ====== check_source ====== //
pub fn check_source(source: &str, limits: ParseLimits) -> Vec<Diagnostic> {
    analyze_source(source, limits).diagnostics
}

// ====== analyze_source ====== //
pub fn analyze_source(source: &str, limits: ParseLimits) -> AnalysisReport {
    let report = parse_source(source, limits);
    if !report.diagnostics.is_empty() {
        return AnalysisReport {
            program: report.program,
            expression_types: Vec::new(),
            copyable_structs: Vec::new(),
            diagnostics: report.diagnostics,
        };
    }
    if let Some(import) = report.program.imports.first() {
        return AnalysisReport {
            diagnostics: vec![Diagnostic::new(
                ErrorKind::Module(ModuleError::FileContext),
                import.span,
            )],
            program: report.program,
            expression_types: Vec::new(),
            copyable_structs: Vec::new(),
        };
    }
    analyze_program(report.program, limits)
}

// ====== analyze_program ====== //
pub(crate) fn analyze_program(program: Program, limits: ParseLimits) -> AnalysisReport {
    let maximum_errors = limits.maximum_errors.max(1);
    let mut diagnostics = Vec::new();
    check_function_context(&program, &mut diagnostics, maximum_errors);
    let structs = build_struct_table(&program, &mut diagnostics, maximum_errors);
    let signatures = check_function_calls(&program, &structs, &mut diagnostics, maximum_errors);
    let expression_types = check_names_and_conditions(
        &program,
        (&signatures, &structs),
        &mut diagnostics,
        maximum_errors,
    );
    check_output(
        &program,
        &expression_types,
        &mut diagnostics,
        maximum_errors,
    );
    check_return_paths(&program, &mut diagnostics, maximum_errors);
    diagnostics.sort_by_key(|diagnostic| diagnostic.span.start.byte_offset);
    let copyable_structs = structs
        .entries
        .iter()
        .map(|entry| entry.is_copyable)
        .collect();
    diagnostics.truncate(maximum_errors);
    AnalysisReport {
        program,
        expression_types,
        copyable_structs,
        diagnostics,
    }
}

// ====== check_function_context ====== //
fn check_function_context(
    program: &Program,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) {
    let mut has_entry_point = false;
    for function in &program.functions {
        if function.is_entry_point && has_entry_point {
            diagnostics.push(Diagnostic::new(
                ErrorKind::Semantic(SemanticError::DuplicateMain),
                function.span,
            ));
        }
        has_entry_point |= function.is_entry_point;
        if diagnostics.len() >= maximum_errors {
            break;
        }
        check_function_body(program, function, diagnostics, maximum_errors);
        if diagnostics.len() >= maximum_errors {
            break;
        }
    }
}
