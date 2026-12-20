use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind, Program};
use crate::diagnostics::{Diagnostic, ErrorKind, OutputError};
use crate::semantic_analysis::ExpressionType;
use crate::standard_library::{FormatPart, decode_char, decode_string, parse_format};

// ====== check_output ====== //
pub(super) fn check_output(
    program: &Program,
    types: &[ExpressionType],
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) {
    for (identifier, expression) in program.expressions.iter().enumerate() {
        if diagnostics.len() >= maximum_errors {
            break;
        }
        let error = match &expression.kind {
            ExpressionKind::RawString(raw) => decode_string(raw).err(),
            ExpressionKind::Char(raw) => decode_char(raw).err(),
            ExpressionKind::Call { name, .. } if name == "print" => {
                check_print(program, identifier, types)
            }
            _ => None,
        };
        if let Some(error) = error {
            diagnostics.push(Diagnostic::new(ErrorKind::Output(error), expression.span));
        }
    }
}

// ====== check_print ====== //
fn check_print(
    program: &Program,
    identifier: ExpressionId,
    types: &[ExpressionType],
) -> Option<OutputError> {
    let ExpressionKind::Call { arguments, .. } = &program.expressions[identifier].kind else {
        return None;
    };
    let Some(&format) = arguments.first() else {
        return Some(OutputError::LiteralFormat);
    };
    let ExpressionKind::RawString(raw) = &program.expressions[format].kind else {
        return Some(OutputError::LiteralFormat);
    };
    let parts = match parse_format(raw) {
        Ok(parts) => parts,
        Err(OutputError::InvalidEscape) => return None,
        Err(error) => return Some(error),
    };
    check_print_arguments(arguments, types, &parts)
}

// ====== check_print_arguments ====== //
fn check_print_arguments(
    arguments: &[ExpressionId],
    types: &[ExpressionType],
    parts: &[FormatPart],
) -> Option<OutputError> {
    let slots: Vec<_> = parts
        .iter()
        .filter(|part| !matches!(part, FormatPart::Text(_)))
        .collect();
    if slots.len() != arguments.len() - 1 {
        return Some(OutputError::ArgumentCount);
    }
    for (part, &argument) in slots.iter().zip(arguments.iter().skip(1)) {
        if !is_argument_compatible(part, types[argument]) {
            return Some(OutputError::ArgumentType);
        }
    }
    None
}

// ====== is_argument_compatible ====== //
fn is_argument_compatible(part: &FormatPart, kind: ExpressionType) -> bool {
    if matches!(kind, ExpressionType::Unresolved | ExpressionType::Void) {
        return true;
    }
    match part {
        FormatPart::Integer => kind.is_integer(),
        FormatPart::Float => kind.is_float(),
        FormatPart::Character => kind == ExpressionType::Char,
        FormatPart::LiteralText => kind == ExpressionType::String,
        _ => true,
    }
}
