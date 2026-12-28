use super::references::{GraphContext, expect_type};
use crate::diagnostics::{ControlFlowError, Diagnostic, Span};
use crate::integer_kind::IntegerKind;
use crate::intermediate_representation::control_flow::{
    BorrowKind, FlowPathStep, Step, StepKind, create_error,
};
use crate::intermediate_representation::{
    AccessMode, BinaryOperator, Binding, BuiltinFunction, CallTarget, Constant, PrimitiveType,
};

// ====== check_step_types ====== //
pub(super) fn check_step_types(context: &GraphContext, step: &Step) -> Result<(), Diagnostic> {
    match &step.kind {
        StepKind::DeclareBinding { .. }
        | StepKind::StoreBinding { .. }
        | StepKind::IncrementBinding { .. }
        | StepKind::ReadIntoBinding { .. } => check_binding_step(context, &step.kind, step.span),
        StepKind::StoreField {
            binding,
            path,
            source,
        } => check_field_store(context, (*binding, path, *source), step.span),
        StepKind::StorePath {
            binding,
            path,
            source,
        } => check_path_store(context, (*binding, path, *source), step.span),
        StepKind::Discard { source } => {
            context.read_temporary_type(*source, step.span)?;
            Ok(())
        }
        StepKind::Copy { target, source } => {
            let target_type = context.read_temporary_type(*target, step.span)?;
            let source_type = context.read_temporary_type(*source, step.span)?;
            expect_type(target_type, source_type, step.span)
        }
        StepKind::EnterScope | StepKind::LeaveScope => Ok(()),
        _ => check_value_step(context, &step.kind, step.span),
    }
}
// ====== check_value_step ====== //
fn check_value_step(context: &GraphContext, kind: &StepKind, span: Span) -> Result<(), Diagnostic> {
    match kind {
        StepKind::LoadConstant { target, value } => {
            let target_type = context.read_temporary_type(*target, span)?;
            check_constant(value, target_type, span)
        }
        StepKind::LoadBinding { target, binding } | StepKind::MoveBinding { target, binding } => {
            let target_type = context.read_temporary_type(*target, span)?;
            let binding = read_binding(context, *binding, span)?;
            expect_type(target_type, binding.value_type, span)
        }
        StepKind::BorrowBinding {
            target,
            binding,
            kind,
        } => check_borrow(context, (*target, *binding, *kind), span),
        StepKind::LoadField {
            target,
            binding,
            path,
        } => check_field_load(context, (*target, *binding, path), span),
        StepKind::BorrowField {
            target,
            binding,
            path,
            kind,
        } => check_field_borrow(context, (*target, *binding, path), *kind, span),
        StepKind::Construct {
            target,
            struct_id,
            fields,
        } => check_construction(context, (*target, *struct_id, fields), span),
        StepKind::ConstructArray { target, elements } => {
            check_array_construction(context, *target, elements, span)
        }
        StepKind::RepeatArray {
            target,
            value,
            count,
        } => check_array_repeat(context, (*target, *value, *count), span),
        StepKind::LoadIndex {
            target,
            array,
            index,
        } => check_index_load(context, (*target, *array, *index), span),
        StepKind::LoadFieldOf {
            target,
            object,
            field,
        } => check_field_of_load(context, (*target, *object, *field), span),
        _ => check_operation_step(context, kind, span),
    }
}

// ====== check_operation_step ====== //
fn check_operation_step(
    context: &GraphContext,
    kind: &StepKind,
    span: Span,
) -> Result<(), Diagnostic> {
    match kind {
        StepKind::CheckedNegate { target, operand } => {
            check_negation(context, (*target, *operand), span)
        }
        StepKind::LogicalNot { target, operand } => {
            let target_type = context.read_temporary_type(*target, span)?;
            let operand_type = context.read_temporary_type(*operand, span)?;
            expect_type(operand_type, PrimitiveType::Boolean, span)?;
            expect_type(target_type, PrimitiveType::Boolean, span)
        }
        StepKind::BitwiseNot { target, operand } => {
            let target_type = context.read_temporary_type(*target, span)?;
            let operand_type = context.read_temporary_type(*operand, span)?;
            expect_integer(operand_type, span)?;
            expect_type(target_type, operand_type, span)
        }
        StepKind::Binary {
            target,
            operator,
            left,
            right,
        } => {
            let types = [*target, *left, *right]
                .map(|temporary| context.read_temporary_type(temporary, span));
            let [target_type, left_type, right_type] = types;
            check_binary(*operator, (target_type?, left_type?, right_type?), span)
        }
        StepKind::Call {
            target,
            callee,
            arguments,
            ..
        } => check_call(context, (*target, *callee, arguments), span),
        _ => Err(create_error(ControlFlowError::InvalidReference, span)),
    }
}

// ====== check_negation ====== //
fn check_negation(
    context: &GraphContext,
    operands: (usize, usize),
    span: Span,
) -> Result<(), Diagnostic> {
    let target_type = context.read_temporary_type(operands.0, span)?;
    let operand_type = context.read_temporary_type(operands.1, span)?;
    expect_numeric(operand_type, span)?;
    expect_type(target_type, operand_type, span)
}

// ====== check_binding_step ====== //
fn check_binding_step(
    context: &GraphContext,
    kind: &StepKind,
    span: Span,
) -> Result<(), Diagnostic> {
    match kind {
        StepKind::DeclareBinding { binding, source } => {
            let source_type = context.read_temporary_type(*source, span)?;
            let binding = read_binding(context, *binding, span)?;
            expect_type(source_type, binding.value_type, span)
        }
        StepKind::StoreBinding { binding, source } => {
            let source_type = context.read_temporary_type(*source, span)?;
            let binding = read_binding(context, *binding, span)?;
            expect_mutable(binding, span)?;
            expect_type(source_type, binding.value_type, span)
        }
        StepKind::IncrementBinding { binding } => {
            let binding = read_binding(context, *binding, span)?;
            expect_mutable(binding, span)?;
            expect_integer(binding.value_type, span)
        }
        StepKind::ReadIntoBinding { target, binding } => {
            let target_type = context.read_temporary_type(*target, span)?;
            let binding = read_binding(context, *binding, span)?;
            expect_mutable(binding, span)?;
            expect_type(target_type, PrimitiveType::Void, span)
        }
        _ => Err(create_error(ControlFlowError::InvalidReference, span)),
    }
}

// ====== read_binding ====== //
fn read_binding<'graph>(
    context: &GraphContext<'graph>,
    binding: usize,
    span: Span,
) -> Result<&'graph Binding, Diagnostic> {
    context
        .program
        .bindings
        .get(binding)
        .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))
}

// ====== check_constant ====== //
fn check_constant(
    value: &Constant,
    target_type: PrimitiveType,
    span: Span,
) -> Result<(), Diagnostic> {
    let is_compatible = match (value, target_type) {
        (Constant::Integer(number), PrimitiveType::Integer(kind)) => kind.contains(*number),
        (Constant::Float(_), PrimitiveType::Float(_)) => true,
        (Constant::Char(_), PrimitiveType::Char) => true,
        (Constant::Boolean(_), PrimitiveType::Boolean) => true,
        (Constant::String(_), PrimitiveType::String) => true,
        _ => false,
    };
    if is_compatible {
        return Ok(());
    }
    Err(create_error(ControlFlowError::TypeMismatch, span))
}

// ====== check_binary ====== //
fn check_binary(
    operator: BinaryOperator,
    types: (PrimitiveType, PrimitiveType, PrimitiveType),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target_type, left_type, right_type) = types;
    expect_type(left_type, right_type, span)?;
    let expected = match operator {
        BinaryOperator::CheckedAdd
        | BinaryOperator::CheckedSubtract
        | BinaryOperator::CheckedMultiply
        | BinaryOperator::CheckedDivide => {
            expect_numeric(left_type, span)?;
            left_type
        }
        BinaryOperator::CheckedRemainder
        | BinaryOperator::BitwiseAnd
        | BinaryOperator::BitwiseXor
        | BinaryOperator::BitwiseOr
        | BinaryOperator::CheckedShiftLeft
        | BinaryOperator::CheckedShiftRight => {
            expect_integer(left_type, span)?;
            left_type
        }
        BinaryOperator::ShortCircuitAnd | BinaryOperator::ShortCircuitOr => {
            expect_type(left_type, PrimitiveType::Boolean, span)?;
            PrimitiveType::Boolean
        }
        _ => PrimitiveType::Boolean,
    };
    expect_type(target_type, expected, span)
}

// ====== check_call ====== //
fn check_call(
    context: &GraphContext,
    call: (usize, CallTarget, &[usize]),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target, callee, arguments) = call;
    let target_type = context.read_temporary_type(target, span)?;
    match callee {
        CallTarget::Function(identifier) => {
            let function = context
                .program
                .functions
                .get(identifier)
                .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))?;
            if function.parameters.len() != arguments.len() {
                return Err(create_error(ControlFlowError::TypeMismatch, span));
            }
            for (&argument, &parameter) in arguments.iter().zip(&function.parameters) {
                let argument_type = context.read_temporary_type(argument, span)?;
                let parameter = read_binding(context, parameter, span)?;
                expect_type(argument_type, parameter.value_type, span)?;
            }
            expect_type(target_type, function.result_type, span)
        }
        CallTarget::Builtin(builtin) => {
            check_builtin(context, (target_type, builtin, arguments), span)
        }
    }
}

// ====== check_builtin ====== //
fn check_builtin(
    context: &GraphContext,
    call: (PrimitiveType, BuiltinFunction, &[usize]),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target_type, builtin, arguments) = call;
    for &argument in arguments {
        context.read_temporary_type(argument, span)?;
    }
    match builtin {
        BuiltinFunction::Print => check_print(context, (target_type, arguments), span),
        BuiltinFunction::ReadLine => {
            if !arguments.is_empty() {
                return Err(create_error(ControlFlowError::TypeMismatch, span));
            }
            expect_type(target_type, PrimitiveType::String, span)
        }
        BuiltinFunction::ReadInto => Err(create_error(ControlFlowError::Unsupported, span)),
        BuiltinFunction::ConvertInteger(kind) | BuiltinFunction::ParseInteger(kind) => {
            expect_type(target_type, PrimitiveType::Integer(kind), span)
        }
        BuiltinFunction::ConvertFloat(kind) => {
            expect_type(target_type, PrimitiveType::Float(kind), span)
        }
        BuiltinFunction::ListNew
        | BuiltinFunction::ListLen
        | BuiltinFunction::ListPush
        | BuiltinFunction::ListPop => {
            check_list_builtin(context, (target_type, builtin, arguments), span)
        }
        _ => check_buffer_builtin(context, (target_type, builtin, arguments), span),
    }
}

const INDEX_TYPE: PrimitiveType = PrimitiveType::Integer(IntegerKind::I32);
const COLOR_TYPE: PrimitiveType = PrimitiveType::Integer(IntegerKind::U32);
const BYTE_TYPE: PrimitiveType = PrimitiveType::Integer(IntegerKind::U8);

// ====== check_list_builtin ====== //
fn check_list_builtin(
    context: &GraphContext,
    call: (PrimitiveType, BuiltinFunction, &[usize]),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target_type, builtin, arguments) = call;
    match builtin {
        BuiltinFunction::ListNew => {
            if !arguments.is_empty() || !matches!(target_type, PrimitiveType::List(_)) {
                return Err(create_error(ControlFlowError::TypeMismatch, span));
            }
            Ok(())
        }
        BuiltinFunction::ListLen => {
            let [list_arg] = arguments else {
                return Err(create_error(ControlFlowError::TypeMismatch, span));
            };
            if !matches!(
                context.read_temporary_type(*list_arg, span)?,
                PrimitiveType::List(_)
            ) {
                return Err(create_error(ControlFlowError::TypeMismatch, span));
            }
            expect_type(target_type, INDEX_TYPE, span)
        }
        BuiltinFunction::ListPop => {
            let [list_arg] = arguments else {
                return Err(create_error(ControlFlowError::TypeMismatch, span));
            };
            let PrimitiveType::List(element) = context.read_temporary_type(*list_arg, span)? else {
                return Err(create_error(ControlFlowError::TypeMismatch, span));
            };
            expect_type(target_type, element.to_primitive_type(), span)
        }
        BuiltinFunction::ListPush => {
            let [list_arg, value_arg] = arguments else {
                return Err(create_error(ControlFlowError::TypeMismatch, span));
            };
            let PrimitiveType::List(element) = context.read_temporary_type(*list_arg, span)? else {
                return Err(create_error(ControlFlowError::TypeMismatch, span));
            };
            expect_type(
                context.read_temporary_type(*value_arg, span)?,
                element.to_primitive_type(),
                span,
            )?;
            expect_type(target_type, PrimitiveType::Void, span)
        }
        _ => Err(create_error(ControlFlowError::Unsupported, span)),
    }
}

// ====== read_buffer_signature ====== //
fn read_buffer_signature(
    builtin: BuiltinFunction,
) -> Option<(&'static [PrimitiveType], PrimitiveType)> {
    let buffer = PrimitiveType::Buffer;
    match builtin {
        BuiltinFunction::BufferNew => Some((&[INDEX_TYPE], buffer)),
        BuiltinFunction::BufferLen => Some((&[PrimitiveType::Buffer], INDEX_TYPE)),
        BuiltinFunction::BufferGet => Some((&[PrimitiveType::Buffer, INDEX_TYPE], BYTE_TYPE)),
        BuiltinFunction::BufferSet => Some((
            &[PrimitiveType::Buffer, INDEX_TYPE, BYTE_TYPE],
            PrimitiveType::Void,
        )),
        BuiltinFunction::BufferCopy => Some((&[PrimitiveType::Buffer], buffer)),
        BuiltinFunction::UiOpen => Some((
            &[PrimitiveType::String, INDEX_TYPE, INDEX_TYPE],
            PrimitiveType::Void,
        )),
        BuiltinFunction::UiFrame => Some((&[], PrimitiveType::Boolean)),
        BuiltinFunction::UiClear => Some((&[COLOR_TYPE], PrimitiveType::Void)),
        BuiltinFunction::UiRect => Some((
            &[
                INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, COLOR_TYPE, INDEX_TYPE, COLOR_TYPE,
                INDEX_TYPE,
            ],
            PrimitiveType::Void,
        )),
        BuiltinFunction::UiButton => Some((
            &[
                INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, COLOR_TYPE, COLOR_TYPE,
                INDEX_TYPE, COLOR_TYPE, COLOR_TYPE, INDEX_TYPE,
            ],
            PrimitiveType::Boolean,
        )),
        BuiltinFunction::UiText => Some((
            &[
                INDEX_TYPE,
                INDEX_TYPE,
                INDEX_TYPE,
                INDEX_TYPE,
                PrimitiveType::String,
                COLOR_TYPE,
                INDEX_TYPE,
                PrimitiveType::String,
                INDEX_TYPE,
                INDEX_TYPE,
            ],
            PrimitiveType::Void,
        )),
        BuiltinFunction::UiTextInt => Some((
            &[
                INDEX_TYPE,
                INDEX_TYPE,
                INDEX_TYPE,
                INDEX_TYPE,
                PrimitiveType::String,
                INDEX_TYPE,
                COLOR_TYPE,
                INDEX_TYPE,
                PrimitiveType::String,
                INDEX_TYPE,
                INDEX_TYPE,
            ],
            PrimitiveType::Void,
        )),
        BuiltinFunction::UiPresent | BuiltinFunction::UiClose => Some((&[], PrimitiveType::Void)),
        BuiltinFunction::UiAnimInit => Some((&[INDEX_TYPE, INDEX_TYPE], PrimitiveType::Void)),
        BuiltinFunction::UiMaximizedSize => Some((&[INDEX_TYPE, INDEX_TYPE], PrimitiveType::Void)),
        BuiltinFunction::UiAnimStart => {
            Some((&[INDEX_TYPE, INDEX_TYPE, INDEX_TYPE], PrimitiveType::Void))
        }
        BuiltinFunction::UiAnimGet => Some((&[INDEX_TYPE], INDEX_TYPE)),
        BuiltinFunction::UiWidth | BuiltinFunction::UiHeight => Some((&[], INDEX_TYPE)),
        BuiltinFunction::UiShadow => Some((
            &[
                INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE,
            ],
            PrimitiveType::Void,
        )),
        BuiltinFunction::UiPollKey => Some((&[], INDEX_TYPE)),
        BuiltinFunction::UiTextInput => Some((
            &[
                INDEX_TYPE,
                INDEX_TYPE,
                INDEX_TYPE,
                INDEX_TYPE,
                INDEX_TYPE,
                COLOR_TYPE,
                COLOR_TYPE,
                INDEX_TYPE,
                COLOR_TYPE,
                COLOR_TYPE,
                INDEX_TYPE,
                PrimitiveType::String,
                COLOR_TYPE,
                COLOR_TYPE,
                PrimitiveType::String,
                INDEX_TYPE,
                INDEX_TYPE,
            ],
            INDEX_TYPE,
        )),
        BuiltinFunction::UiInputGet => Some((&[INDEX_TYPE], PrimitiveType::String)),
        BuiltinFunction::UiInputSet => {
            Some((&[INDEX_TYPE, PrimitiveType::String], PrimitiveType::Void))
        }
        BuiltinFunction::UiInputFocused => Some((&[INDEX_TYPE], PrimitiveType::Boolean)),
        BuiltinFunction::UiClipPush => Some((
            &[INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE],
            PrimitiveType::Void,
        )),
        BuiltinFunction::UiClipPop => Some((&[], PrimitiveType::Void)),
        BuiltinFunction::UiScrollBegin => Some((
            &[
                INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE,
            ],
            INDEX_TYPE,
        )),
        BuiltinFunction::UiScrollEnd => Some((
            &[
                INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE, INDEX_TYPE,
            ],
            PrimitiveType::Void,
        )),
        BuiltinFunction::UiScrollGet => Some((&[INDEX_TYPE], INDEX_TYPE)),
        BuiltinFunction::UiScrollSet => Some((&[INDEX_TYPE, INDEX_TYPE], PrimitiveType::Void)),
        BuiltinFunction::StrLen | BuiltinFunction::SysExec => {
            Some((&[PrimitiveType::String], INDEX_TYPE))
        }
        BuiltinFunction::StrByteAt => Some((&[PrimitiveType::String, INDEX_TYPE], BYTE_TYPE)),
        BuiltinFunction::StrSlice => Some((
            &[PrimitiveType::String, INDEX_TYPE, INDEX_TYPE],
            PrimitiveType::String,
        )),
        BuiltinFunction::StrConcat => Some((
            &[PrimitiveType::String, PrimitiveType::String],
            PrimitiveType::String,
        )),
        BuiltinFunction::IntToStr | BuiltinFunction::ArgGet => {
            Some((&[INDEX_TYPE], PrimitiveType::String))
        }
        BuiltinFunction::ArgCount => Some((&[], INDEX_TYPE)),
        BuiltinFunction::FileExists => Some((&[PrimitiveType::String], PrimitiveType::Boolean)),
        BuiltinFunction::FileRead => Some((&[PrimitiveType::String], PrimitiveType::String)),
        BuiltinFunction::FileWrite => Some((
            &[PrimitiveType::String, PrimitiveType::String],
            PrimitiveType::Boolean,
        )),
        _ => None,
    }
}

// ====== check_buffer_builtin ====== //
fn check_buffer_builtin(
    context: &GraphContext,
    call: (PrimitiveType, BuiltinFunction, &[usize]),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target_type, builtin, arguments) = call;
    let Some((parameters, result)) = read_buffer_signature(builtin) else {
        return Err(create_error(ControlFlowError::Unsupported, span));
    };
    if parameters.len() != arguments.len() {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    }
    for (&argument, &expected) in arguments.iter().zip(parameters) {
        expect_type(context.read_temporary_type(argument, span)?, expected, span)?;
    }
    expect_type(target_type, result, span)
}

// ====== check_print ====== //
fn check_print(
    context: &GraphContext,
    call: (PrimitiveType, &[usize]),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target_type, arguments) = call;
    let first = arguments
        .first()
        .ok_or_else(|| create_error(ControlFlowError::TypeMismatch, span))?;
    let first_type = context.read_temporary_type(*first, span)?;
    expect_type(first_type, PrimitiveType::String, span)?;
    expect_type(target_type, PrimitiveType::Void, span)
}

// ====== expect_integer ====== //
fn expect_integer(value_type: PrimitiveType, span: Span) -> Result<(), Diagnostic> {
    if matches!(value_type, PrimitiveType::Integer(_)) {
        return Ok(());
    }
    Err(create_error(ControlFlowError::TypeMismatch, span))
}

// ====== expect_numeric ====== //
fn expect_numeric(value_type: PrimitiveType, span: Span) -> Result<(), Diagnostic> {
    if matches!(
        value_type,
        PrimitiveType::Integer(_) | PrimitiveType::Float(_)
    ) {
        return Ok(());
    }
    Err(create_error(ControlFlowError::TypeMismatch, span))
}

// ====== expect_mutable ====== //
fn expect_mutable(binding: &Binding, span: Span) -> Result<(), Diagnostic> {
    if binding.is_constant {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    }
    Ok(())
}

// ====== check_borrow ====== //
fn check_borrow(
    context: &GraphContext,
    borrow: (usize, usize, BorrowKind),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target, binding, kind) = borrow;
    let target_type = context.read_temporary_type(target, span)?;
    let binding = read_binding(context, binding, span)?;
    expect_type(target_type, binding.value_type, span)?;
    if kind == BorrowKind::Exclusive {
        expect_mutable(binding, span)?;
    }
    Ok(())
}

// ====== resolve_field_type ====== //
fn resolve_field_type(
    context: &GraphContext,
    place: (usize, &[usize]),
    span: Span,
) -> Result<PrimitiveType, Diagnostic> {
    let (binding, path) = place;
    let mut current = read_binding(context, binding, span)?.value_type;
    if path.is_empty() {
        return Err(create_error(ControlFlowError::InvalidReference, span));
    }
    for &index in path {
        let PrimitiveType::Struct(identifier) = current else {
            return Err(create_error(ControlFlowError::TypeMismatch, span));
        };
        current = context
            .program
            .structs
            .get(identifier)
            .and_then(|definition| definition.fields.get(index))
            .map(|field| field.value_type)
            .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))?;
    }
    Ok(current)
}

// ====== check_field_load ====== //
fn check_field_load(
    context: &GraphContext,
    load: (usize, usize, &[usize]),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target, binding, path) = load;
    let field_type = resolve_field_type(context, (binding, path), span)?;
    if context.program.is_move_type(field_type) {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    }
    expect_type(context.read_temporary_type(target, span)?, field_type, span)
}

// ====== check_field_borrow ====== //
fn check_field_borrow(
    context: &GraphContext,
    place: (usize, usize, &[usize]),
    kind: BorrowKind,
    span: Span,
) -> Result<(), Diagnostic> {
    let (target, binding, path) = place;
    let field_type = resolve_field_type(context, (binding, path), span)?;
    expect_type(context.read_temporary_type(target, span)?, field_type, span)?;
    if kind == BorrowKind::Exclusive {
        expect_mutable(read_binding(context, binding, span)?, span)?;
    }
    Ok(())
}

// ====== check_field_store ====== //
fn check_field_store(
    context: &GraphContext,
    store: (usize, &[usize], usize),
    span: Span,
) -> Result<(), Diagnostic> {
    let (binding, path, source) = store;
    let field_type = resolve_field_type(context, (binding, path), span)?;
    let metadata = read_binding(context, binding, span)?;
    expect_mutable(metadata, span)?;
    if metadata.access == AccessMode::Shared {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    }
    expect_type(context.read_temporary_type(source, span)?, field_type, span)
}

// ====== check_construction ====== //
fn check_construction(
    context: &GraphContext,
    construction: (usize, usize, &[usize]),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target, struct_id, fields) = construction;
    let definition = context
        .program
        .structs
        .get(struct_id)
        .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))?;
    if definition.fields.len() != fields.len() {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    }
    for (&field, expected) in fields.iter().zip(&definition.fields) {
        expect_type(
            context.read_temporary_type(field, span)?,
            expected.value_type,
            span,
        )?;
    }
    let target_type = context.read_temporary_type(target, span)?;
    expect_type(target_type, PrimitiveType::Struct(struct_id), span)
}

// ====== check_array_construction ====== //
fn check_array_construction(
    context: &GraphContext,
    target: usize,
    elements: &[usize],
    span: Span,
) -> Result<(), Diagnostic> {
    let PrimitiveType::Array { element, length } = context.read_temporary_type(target, span)?
    else {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    };
    if elements.len() != length {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    }
    let expected = element.to_primitive_type();
    for &item in elements {
        expect_type(context.read_temporary_type(item, span)?, expected, span)?;
    }
    Ok(())
}

// ====== check_array_repeat ====== //
fn check_array_repeat(
    context: &GraphContext,
    repeat: (usize, usize, usize),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target, value, count) = repeat;
    let PrimitiveType::Array { element, length } = context.read_temporary_type(target, span)?
    else {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    };
    if count != length {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    }
    expect_type(
        context.read_temporary_type(value, span)?,
        element.to_primitive_type(),
        span,
    )
}

// ====== check_index_load ====== //
fn check_index_load(
    context: &GraphContext,
    load: (usize, usize, usize),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target, array, index) = load;
    let (PrimitiveType::Array { element, .. } | PrimitiveType::List(element)) =
        context.read_temporary_type(array, span)?
    else {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    };
    expect_type(context.read_temporary_type(index, span)?, INDEX_TYPE, span)?;
    expect_type(
        context.read_temporary_type(target, span)?,
        element.to_primitive_type(),
        span,
    )
}

// ====== check_field_of_load ====== //
fn check_field_of_load(
    context: &GraphContext,
    load: (usize, usize, usize),
    span: Span,
) -> Result<(), Diagnostic> {
    let (target, object, field) = load;
    let PrimitiveType::Struct(struct_id) = context.read_temporary_type(object, span)? else {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    };
    let field_type = context
        .program
        .structs
        .get(struct_id)
        .and_then(|definition| definition.fields.get(field))
        .map(|entry| entry.value_type)
        .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))?;
    expect_type(context.read_temporary_type(target, span)?, field_type, span)
}

// ====== check_path_store ====== //
fn check_path_store(
    context: &GraphContext,
    store: (usize, &[FlowPathStep], usize),
    span: Span,
) -> Result<(), Diagnostic> {
    let (binding, path, source) = store;
    let metadata = read_binding(context, binding, span)?;
    expect_mutable(metadata, span)?;
    if metadata.access == AccessMode::Shared || path.is_empty() {
        return Err(create_error(ControlFlowError::TypeMismatch, span));
    }
    let mut current = metadata.value_type;
    for step in path {
        current = match step {
            FlowPathStep::Field(field) => {
                let PrimitiveType::Struct(struct_id) = current else {
                    return Err(create_error(ControlFlowError::TypeMismatch, span));
                };
                context
                    .program
                    .structs
                    .get(struct_id)
                    .and_then(|definition| definition.fields.get(*field))
                    .map(|entry| entry.value_type)
                    .ok_or_else(|| create_error(ControlFlowError::InvalidReference, span))?
            }
            FlowPathStep::Index(index) => {
                expect_type(context.read_temporary_type(*index, span)?, INDEX_TYPE, span)?;
                let (PrimitiveType::Array { element, .. } | PrimitiveType::List(element)) = current
                else {
                    return Err(create_error(ControlFlowError::TypeMismatch, span));
                };
                element.to_primitive_type()
            }
        };
    }
    expect_type(context.read_temporary_type(source, span)?, current, span)
}
