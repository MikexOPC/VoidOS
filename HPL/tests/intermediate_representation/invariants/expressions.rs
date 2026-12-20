use super::calls::check_call;
use language_compiler::intermediate_representation::{
    BinaryOperator, Constant, ExpressionKind, IntermediateProgram, PrimitiveType,
};

// ====== check_expressions ====== //
pub(super) fn check_expressions(program: &IntermediateProgram) {
    for (identifier, expression) in program.expressions.iter().enumerate() {
        match &expression.kind {
            ExpressionKind::Constant(constant) => check_constant(constant, expression.value_type),
            ExpressionKind::Load(binding)
            | ExpressionKind::InputDestination(binding)
            | ExpressionKind::SharedBorrow(binding)
            | ExpressionKind::ExclusiveBorrow(binding) => {
                assert_eq!(expression.value_type, program.bindings[*binding].value_type);
            }
            ExpressionKind::LoadField { binding, path }
            | ExpressionKind::SharedFieldBorrow { binding, path }
            | ExpressionKind::ExclusiveFieldBorrow { binding, path } => {
                assert!(!path.is_empty());
                assert!(*binding < program.bindings.len());
            }
            ExpressionKind::Construct { struct_id, fields } => {
                assert_eq!(expression.value_type, PrimitiveType::Struct(*struct_id));
                assert_eq!(fields.len(), program.structs[*struct_id].fields.len());
                assert!(fields.iter().all(|&field| field < identifier));
            }
            ExpressionKind::ConstructArray(elements) => {
                let PrimitiveType::Array { element, length } = expression.value_type else {
                    panic!("ConstructArray deve produrre PrimitiveType::Array");
                };
                assert_eq!(elements.len(), length);
                assert!(elements.iter().all(|&item| {
                    item < identifier
                        && program.expressions[item].value_type == element.to_primitive_type()
                }));
            }
            ExpressionKind::RepeatArray { value, count } => {
                let PrimitiveType::Array { element, length } = expression.value_type else {
                    panic!("RepeatArray deve produrre PrimitiveType::Array");
                };
                assert_eq!(*count, length);
                assert!(*value < identifier);
                assert_eq!(
                    program.expressions[*value].value_type,
                    element.to_primitive_type()
                );
            }
            ExpressionKind::LoadIndex { array, index } => {
                assert!(*array < identifier && *index < identifier);
                let PrimitiveType::Array { element, .. } = program.expressions[*array].value_type
                else {
                    panic!("LoadIndex richiede un array");
                };
                assert_eq!(expression.value_type, element.to_primitive_type());
            }
            ExpressionKind::LoadFieldOf { object, field } => {
                assert!(*object < identifier);
                let PrimitiveType::Struct(struct_id) = program.expressions[*object].value_type
                else {
                    panic!("LoadFieldOf richiede una struct");
                };
                assert_eq!(
                    expression.value_type,
                    program.structs[struct_id].fields[*field].value_type
                );
            }
            ExpressionKind::CheckedNegate(operand) => {
                check_negation(program, identifier, *operand);
            }
            ExpressionKind::LogicalNot(operand) => {
                assert!(*operand < identifier);
                assert_eq!(expression.value_type, PrimitiveType::Boolean);
                assert_eq!(
                    program.expressions[*operand].value_type,
                    PrimitiveType::Boolean
                );
            }
            ExpressionKind::BitwiseNot(operand) => {
                assert!(*operand < identifier);
                assert_eq!(
                    expression.value_type,
                    program.expressions[*operand].value_type
                );
                assert!(matches!(expression.value_type, PrimitiveType::Integer(_)));
            }
            ExpressionKind::Binary {
                operator,
                left,
                right,
            } => {
                assert!(*left < identifier && *right < identifier);
                check_binary(program, identifier, (*operator, *left, *right));
            }
            ExpressionKind::Call { target, arguments } => {
                assert!(arguments.iter().all(|&argument| argument < identifier));
                check_call(program, identifier, (*target, arguments));
            }
        }
    }
}

// ====== check_negation ====== //
fn check_negation(program: &IntermediateProgram, identifier: usize, operand: usize) {
    assert!(operand < identifier);
    let value_type = program.expressions[identifier].value_type;
    assert_eq!(value_type, program.expressions[operand].value_type);
    assert!(matches!(
        value_type,
        PrimitiveType::Integer(_) | PrimitiveType::Float(_)
    ));
}

// ====== check_constant ====== //
fn check_constant(constant: &Constant, value_type: PrimitiveType) {
    match constant {
        Constant::Boolean(_) => assert_eq!(value_type, PrimitiveType::Boolean),
        Constant::String(_) => assert_eq!(value_type, PrimitiveType::String),
        Constant::Float(_) => assert!(matches!(value_type, PrimitiveType::Float(_))),
        Constant::Char(_) => assert_eq!(value_type, PrimitiveType::Char),
        Constant::Integer(value) => match value_type {
            PrimitiveType::Integer(kind) => assert!(kind.contains(*value)),
            _ => panic!("costante intera con tipo intero"),
        },
    }
}

// ====== check_binary ====== //
fn check_binary(
    program: &IntermediateProgram,
    identifier: usize,
    operation: (BinaryOperator, usize, usize),
) {
    let (operator, left, right) = operation;
    let left_type = program.expressions[left].value_type;
    assert_eq!(left_type, program.expressions[right].value_type);
    let expected = match operator {
        BinaryOperator::CheckedAdd
        | BinaryOperator::CheckedSubtract
        | BinaryOperator::CheckedMultiply
        | BinaryOperator::CheckedDivide => {
            assert!(matches!(
                left_type,
                PrimitiveType::Integer(_) | PrimitiveType::Float(_)
            ));
            left_type
        }
        BinaryOperator::CheckedRemainder
        | BinaryOperator::BitwiseAnd
        | BinaryOperator::BitwiseXor
        | BinaryOperator::BitwiseOr
        | BinaryOperator::CheckedShiftLeft
        | BinaryOperator::CheckedShiftRight => {
            assert!(matches!(left_type, PrimitiveType::Integer(_)));
            left_type
        }
        BinaryOperator::ShortCircuitAnd | BinaryOperator::ShortCircuitOr => {
            assert_eq!(left_type, PrimitiveType::Boolean);
            PrimitiveType::Boolean
        }
        _ => PrimitiveType::Boolean,
    };
    assert_eq!(program.expressions[identifier].value_type, expected);
}
