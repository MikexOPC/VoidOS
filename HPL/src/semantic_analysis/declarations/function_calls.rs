use super::struct_table::StructTable;
use crate::abstract_syntax_tree::{ExpressionKind, Function, Program};
use crate::diagnostics::{Diagnostic, ErrorKind, SemanticError};
use crate::integer_kind::IntegerKind;
use crate::semantic_analysis::ExpressionType;
use crate::semantic_analysis::buffer_operations::find_buffer_operation;
use std::collections::{BTreeMap, btree_map::Entry};

pub(crate) type FunctionSignatures<'program> = BTreeMap<&'program str, Option<&'program Function>>;

// ====== check_function_calls ====== //
pub(crate) fn check_function_calls<'program>(
    program: &'program Program,
    structs: &StructTable<'_>,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) -> FunctionSignatures<'program> {
    let signatures = collect_signatures(program, diagnostics, maximum_errors);
    for expression in &program.expressions {
        if diagnostics.len() >= maximum_errors {
            break;
        }
        let ExpressionKind::Call { name, arguments } = &expression.kind else {
            continue;
        };
        if let Some(error) = check_call(name, arguments.len(), (&signatures, structs)) {
            diagnostics.push(Diagnostic::new(ErrorKind::Semantic(error), expression.span));
        }
    }
    signatures
}

// ====== collect_signatures ====== //
fn collect_signatures<'program>(
    program: &'program Program,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) -> FunctionSignatures<'program> {
    let mut signatures = FunctionSignatures::new();
    for function in &program.functions {
        if diagnostics.len() >= maximum_errors {
            break;
        }
        if function.is_entry_point {
            continue;
        }
        insert_signature(function, &mut signatures, diagnostics);
    }
    signatures
}

// ====== insert_signature ====== //
fn insert_signature<'program>(
    function: &'program Function,
    signatures: &mut FunctionSignatures<'program>,
    diagnostics: &mut Vec<Diagnostic>,
) {
    if let Some(error) = classify_reserved_name(&function.name) {
        diagnostics.push(Diagnostic::new(ErrorKind::Semantic(error), function.span));
        return;
    }
    match signatures.entry(function.name.as_str()) {
        Entry::Vacant(entry) => {
            entry.insert(Some(function));
        }
        Entry::Occupied(mut entry) => {
            *entry.get_mut() = None;
            diagnostics.push(Diagnostic::new(
                ErrorKind::Semantic(SemanticError::DuplicateFunction),
                function.span,
            ));
        }
    }
}

// ====== classify_reserved_name ====== //
fn classify_reserved_name(name: &str) -> Option<SemanticError> {
    if find_buffer_operation(name).is_some()
        || matches!(name, "list_new" | "list_push" | "list_pop" | "list_len")
    {
        return Some(SemanticError::ReservedBufferName);
    }
    if ExpressionType::classify_integer_conversion(name).is_some()
        || ExpressionType::classify_float_conversion(name).is_some()
    {
        return Some(SemanticError::ReservedConversionName);
    }
    if ExpressionType::classify_text_parser(name).is_some() {
        return Some(SemanticError::ReservedTextParserName);
    }
    None
}

// ====== is_wrong_builtin_argument_count ====== //
fn is_wrong_builtin_argument_count(name: &str, argument_count: usize) -> bool {
    if name == "getline" {
        return argument_count > 1;
    }
    if name == "list_new" {
        return argument_count != 0;
    }
    if matches!(name, "list_len" | "list_pop") {
        return argument_count != 1;
    }
    if name == "list_push" {
        return argument_count != 2;
    }
    let is_single_argument_call = ExpressionType::classify_integer_conversion(name).is_some()
        || ExpressionType::classify_float_conversion(name).is_some()
        || ExpressionType::classify_text_parser(name).is_some();
    is_single_argument_call && argument_count != 1
}

// ====== check_call ====== //
fn check_call(
    name: &str,
    argument_count: usize,
    (signatures, structs): (&FunctionSignatures<'_>, &StructTable<'_>),
) -> Option<SemanticError> {
    if is_wrong_builtin_argument_count(name, argument_count) {
        return Some(SemanticError::ArgumentCount);
    }
    if matches!(name, "list_new" | "list_push" | "list_pop" | "list_len") {
        return None;
    }
    if let Some(operation) = find_buffer_operation(name) {
        let is_wrong_count = operation.parameters.len() != argument_count;
        return is_wrong_count.then_some(SemanticError::ArgumentCount);
    }
    if let Some(identifier) = structs.find(name) {
        let is_wrong_count = structs.read_entry(identifier).fields.len() != argument_count;
        return is_wrong_count.then_some(SemanticError::ArgumentCount);
    }
    if is_deferred_call(name) {
        return None;
    }
    match signatures.get(name) {
        Some(Some(function)) if function.parameters.len() != argument_count => {
            Some(SemanticError::ArgumentCount)
        }
        None => Some(SemanticError::UnknownFunction),
        _ => None,
    }
}

// ====== is_deferred_call ====== //
pub(crate) fn is_deferred_call(name: &str) -> bool {
    matches!(
        name,
        "print" | "getline" | "main" | "float" | "double" | "bool"
    ) || IntegerKind::is_reserved_name(name)
        || find_buffer_operation(name).is_some()
}
