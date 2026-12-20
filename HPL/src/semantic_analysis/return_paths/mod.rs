mod flow;
mod traversal;
use crate::abstract_syntax_tree::{Function, Program};
use crate::diagnostics::{Diagnostic, ErrorKind, SemanticError};
use flow::Flow;
use traversal::analyze_body;

// ====== check_return_paths ====== //
pub(super) fn check_return_paths(
    program: &Program,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) {
    if diagnostics.len() >= maximum_errors || !program.functions.iter().any(requires_result) {
        return;
    }
    let mut flows = vec![Flow::default(); program.statements.len()];
    for function in program
        .functions
        .iter()
        .filter(|function| requires_result(function))
    {
        if diagnostics.len() >= maximum_errors {
            break;
        }
        analyze_body(program, function.body, &mut flows);
        if flows[function.body].can_complete {
            diagnostics.push(Diagnostic::new(
                ErrorKind::Semantic(SemanticError::MissingReturnPath),
                program.statements[function.body].span,
            ));
        }
    }
}

// ====== requires_result ====== //
fn requires_result(function: &Function) -> bool {
    !function.is_entry_point && function.return_type != "void"
}
