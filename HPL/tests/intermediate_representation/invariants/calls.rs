use language_compiler::integer_kind::IntegerKind;
use language_compiler::intermediate_representation::{
    BuiltinFunction, CallTarget, ExpressionKind, IntermediateProgram, PrimitiveType,
};

// ====== check_call ====== //
pub(super) fn check_call(
    program: &IntermediateProgram,
    identifier: usize,
    call: (CallTarget, &[usize]),
) {
    let (target, arguments) = call;
    if let CallTarget::Function(function) = target {
        let function = &program.functions[function];
        assert_eq!(arguments.len(), function.parameters.len());
        for (&argument, &parameter) in arguments.iter().zip(&function.parameters) {
            assert_eq!(
                program.expressions[argument].value_type,
                program.bindings[parameter].value_type
            );
        }
        assert_eq!(
            program.expressions[identifier].value_type,
            function.result_type
        );
        return;
    }
    let CallTarget::Builtin(builtin) = target else {
        unreachable!()
    };
    check_builtin(program, identifier, (builtin, arguments));
}

// ====== check_builtin ====== //
fn check_builtin(
    program: &IntermediateProgram,
    identifier: usize,
    call: (BuiltinFunction, &[usize]),
) {
    let (builtin, arguments) = call;
    let expected = match builtin {
        BuiltinFunction::Print => {
            assert!(!arguments.is_empty());
            assert_eq!(
                program.expressions[arguments[0]].value_type,
                PrimitiveType::String
            );
            PrimitiveType::Void
        }
        BuiltinFunction::ReadLine => {
            assert!(arguments.is_empty());
            PrimitiveType::String
        }
        BuiltinFunction::ReadInto => {
            check_input_destination(program, arguments);
            PrimitiveType::Void
        }
        BuiltinFunction::ConvertInteger(kind) | BuiltinFunction::ParseInteger(kind) => {
            PrimitiveType::Integer(kind)
        }
        BuiltinFunction::ConvertFloat(kind) => PrimitiveType::Float(kind),
        _ => check_buffer_builtin(program, builtin, arguments),
    };
    assert_eq!(program.expressions[identifier].value_type, expected);
}

// ====== check_input_destination ====== //
fn check_input_destination(program: &IntermediateProgram, arguments: &[usize]) {
    assert_eq!(arguments.len(), 1);
    assert!(matches!(
        program.expressions[arguments[0]].kind,
        ExpressionKind::InputDestination(_)
    ));
}

// ====== check_buffer_builtin ====== //
fn check_buffer_builtin(
    program: &IntermediateProgram,
    builtin: BuiltinFunction,
    arguments: &[usize],
) -> PrimitiveType {
    let index = PrimitiveType::Integer(IntegerKind::I32);
    let color = PrimitiveType::Integer(IntegerKind::U32);
    let byte = PrimitiveType::Integer(IntegerKind::U8);
    let (parameters, result): (&[PrimitiveType], PrimitiveType) = match builtin {
        BuiltinFunction::BufferNew => (&[index], PrimitiveType::Buffer),
        BuiltinFunction::BufferLen => (&[PrimitiveType::Buffer], index),
        BuiltinFunction::BufferGet => (&[PrimitiveType::Buffer, index], byte),
        BuiltinFunction::BufferSet => (&[PrimitiveType::Buffer, index, byte], PrimitiveType::Void),
        BuiltinFunction::BufferCopy => (&[PrimitiveType::Buffer], PrimitiveType::Buffer),
        BuiltinFunction::UiOpen => (&[PrimitiveType::String, index, index], PrimitiveType::Void),
        BuiltinFunction::UiFrame => (&[], PrimitiveType::Boolean),
        BuiltinFunction::UiClear => (&[color], PrimitiveType::Void),
        BuiltinFunction::UiRect => (
            &[index, index, index, index, color, index, color, index],
            PrimitiveType::Void,
        ),
        BuiltinFunction::UiButton => (
            &[
                index, index, index, index, index, color, color, index, color, color, index,
            ],
            PrimitiveType::Boolean,
        ),
        BuiltinFunction::UiText => (
            &[
                index,
                index,
                index,
                index,
                PrimitiveType::String,
                color,
                index,
                PrimitiveType::String,
                index,
                index,
            ],
            PrimitiveType::Void,
        ),
        BuiltinFunction::UiTextInt => (
            &[
                index,
                index,
                index,
                index,
                PrimitiveType::String,
                index,
                color,
                index,
                PrimitiveType::String,
                index,
                index,
            ],
            PrimitiveType::Void,
        ),
        BuiltinFunction::UiPresent | BuiltinFunction::UiClose => (&[], PrimitiveType::Void),
        BuiltinFunction::UiAnimInit => (&[index, index], PrimitiveType::Void),
        BuiltinFunction::UiAnimStart => (&[index, index, index], PrimitiveType::Void),
        BuiltinFunction::UiAnimGet => (&[index], index),
        BuiltinFunction::UiWidth | BuiltinFunction::UiHeight => (&[], index),
        BuiltinFunction::UiShadow => (
            &[index, index, index, index, index, index],
            PrimitiveType::Void,
        ),
        BuiltinFunction::StrLen | BuiltinFunction::SysExec => (&[PrimitiveType::String], index),
        BuiltinFunction::StrByteAt => (&[PrimitiveType::String, index], byte),
        BuiltinFunction::StrSlice => (
            &[PrimitiveType::String, index, index],
            PrimitiveType::String,
        ),
        BuiltinFunction::StrConcat => (
            &[PrimitiveType::String, PrimitiveType::String],
            PrimitiveType::String,
        ),
        BuiltinFunction::IntToStr | BuiltinFunction::ArgGet => (&[index], PrimitiveType::String),
        BuiltinFunction::ArgCount => (&[], index),
        BuiltinFunction::FileExists => (&[PrimitiveType::String], PrimitiveType::Boolean),
        BuiltinFunction::FileRead => (&[PrimitiveType::String], PrimitiveType::String),
        BuiltinFunction::FileWrite => (
            &[PrimitiveType::String, PrimitiveType::String],
            PrimitiveType::Boolean,
        ),
        _ => unreachable!("solo le operazioni sui buffer o UI"),
    };
    assert_eq!(arguments.len(), parameters.len());
    for (&argument, &expected) in arguments.iter().zip(parameters) {
        assert_eq!(program.expressions[argument].value_type, expected);
    }
    result
}
