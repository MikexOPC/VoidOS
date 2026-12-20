use crate::diagnostics::{Diagnostic, ErrorKind, Position, RuntimeError, Span};
use crate::intermediate_representation::{
    BuiltinFunction, CallTarget, Constant, ExpressionKind, IntermediateProgram,
};
use crate::runtime::ExecutionResult;
use crate::standard_library::{FormatPart, parse_decoded_format};
use std::collections::BTreeMap;

pub(in crate::runtime) struct PreparedProgram {
    pub entry: usize,
    pub formats: BTreeMap<usize, Vec<FormatPart>>,
}

// ====== prepare_execution ====== //
pub(in crate::runtime) fn prepare_execution(
    program: &IntermediateProgram,
) -> ExecutionResult<PreparedProgram> {
    let entry = program
        .functions
        .iter()
        .position(|function| function.is_entry_point)
        .ok_or_else(|| {
            Diagnostic::new(
                ErrorKind::Runtime(RuntimeError::MissingMain),
                Span::point(Position::default()),
            )
        })?;
    let mut formats = BTreeMap::new();
    for (identifier, expression) in program.expressions.iter().enumerate() {
        if let ExpressionKind::Call {
            target: CallTarget::Builtin(BuiltinFunction::Print),
            arguments,
        } = &expression.kind
        {
            formats.insert(
                identifier,
                prepare_format(program, arguments, expression.span)?,
            );
        }
    }
    Ok(PreparedProgram { entry, formats })
}

// ====== prepare_format ====== //
fn prepare_format(
    program: &IntermediateProgram,
    arguments: &[usize],
    span: Span,
) -> ExecutionResult<Vec<FormatPart>> {
    let Some(&argument) = arguments.first() else {
        return Err(Diagnostic::new(
            ErrorKind::Runtime(RuntimeError::Unsupported),
            span,
        ));
    };
    let ExpressionKind::Constant(Constant::String(text)) = &program.expressions[argument].kind
    else {
        return Err(Diagnostic::new(
            ErrorKind::Runtime(RuntimeError::Unsupported),
            span,
        ));
    };
    parse_decoded_format(text).map_err(|error| Diagnostic::new(ErrorKind::Output(error), span))
}
