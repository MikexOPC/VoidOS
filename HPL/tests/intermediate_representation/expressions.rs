mod calls;
use super::lower_program;
use language_compiler::integer_kind::IntegerKind;
use language_compiler::intermediate_representation::{
    BinaryOperator, CallTarget, Constant, ExpressionKind, PrimitiveType,
};

// ====== test_ir_represents_integer_widths_and_signed_minima ====== //
#[test]
fn test_ir_represents_integer_widths_and_signed_minima() {
    let program = lower_program(
        "int main() { int piccolo: i16 = -32768; int grande: i64 = -9223372036854775808; int massimo: u64 = 18446744073709551615; }",
    );
    assert_eq!(program.expressions.len(), 3);
    assert_eq!(
        program.expressions[0].kind,
        ExpressionKind::Constant(Constant::Integer(-32768))
    );
    assert_eq!(
        program.expressions[0].value_type,
        PrimitiveType::Integer(IntegerKind::I16)
    );
    assert_eq!(
        program.expressions[1].kind,
        ExpressionKind::Constant(Constant::Integer(i128::from(i64::MIN)))
    );
    assert_eq!(
        program.expressions[1].value_type,
        PrimitiveType::Integer(IntegerKind::I64)
    );
    assert_eq!(
        program.expressions[2].kind,
        ExpressionKind::Constant(Constant::Integer(i128::from(u64::MAX)))
    );
    assert_eq!(
        program.expressions[2].value_type,
        PrimitiveType::Integer(IntegerKind::U64)
    );
}

// ====== test_ir_decodes_strings_and_boolean_constants ====== //
#[test]
fn test_ir_decodes_strings_and_boolean_constants() {
    let program =
        lower_program(r#"int main() { string testo = "città\n\"\\"; bool attivo = true; }"#);
    assert_eq!(
        program.expressions[0].kind,
        ExpressionKind::Constant(Constant::String("città\n\"\\".to_owned()))
    );
    assert_eq!(
        program.expressions[1].kind,
        ExpressionKind::Constant(Constant::Boolean(true))
    );
}

// ====== test_ir_keeps_checked_arithmetic_operations ====== //
#[test]
fn test_ir_keeps_checked_arithmetic_operations() {
    for (operator, expected) in [
        ("+", BinaryOperator::CheckedAdd),
        ("-", BinaryOperator::CheckedSubtract),
        ("*", BinaryOperator::CheckedMultiply),
        ("/", BinaryOperator::CheckedDivide),
    ] {
        let program = lower_program(&format!("int main() {{ int numero = 10 {operator} 2; }}"));
        assert!(
            matches!(program.expressions[2].kind, ExpressionKind::Binary { operator, left: 0, right: 1 } if operator == expected)
        );
    }
}

// ====== test_ir_keeps_typed_comparisons ====== //
#[test]
fn test_ir_keeps_typed_comparisons() {
    for (operator, expected) in [
        ("==", BinaryOperator::Equal),
        ("!=", BinaryOperator::NotEqual),
        ("<", BinaryOperator::Less),
        ("<=", BinaryOperator::LessOrEqual),
        (">", BinaryOperator::Greater),
        (">=", BinaryOperator::GreaterOrEqual),
    ] {
        let program = lower_program(&format!(
            "int main() {{ bool confronto = 1 {operator} 2; }}"
        ));
        assert_eq!(program.expressions[2].value_type, PrimitiveType::Boolean);
        assert!(
            matches!(program.expressions[2].kind, ExpressionKind::Binary { operator, .. } if operator == expected)
        );
    }
}

// ====== test_ir_keeps_short_circuit_operations_distinct ====== //
#[test]
fn test_ir_keeps_short_circuit_operations_distinct() {
    let program = lower_program("int main() { bool attivo = false && (1 / 0 == 0) || true; }");
    let operators: Vec<_> = program
        .expressions
        .iter()
        .filter_map(|expression| match expression.kind {
            ExpressionKind::Binary { operator, .. } => Some(operator),
            _ => None,
        })
        .collect();
    assert!(operators.contains(&BinaryOperator::ShortCircuitAnd));
    assert!(operators.contains(&BinaryOperator::ShortCircuitOr));
}

// ====== test_ir_resolves_recursive_and_forward_function_calls ====== //
#[test]
fn test_ir_resolves_recursive_and_forward_function_calls() {
    let program = lower_program(
        "function primo(): int { return secondo(); } function secondo(): int { return primo(); } int main() { primo(); }",
    );
    let targets: Vec<_> = program
        .expressions
        .iter()
        .filter_map(|expression| match expression.kind {
            ExpressionKind::Call { target, .. } => Some(target),
            _ => None,
        })
        .collect();
    assert_eq!(
        targets,
        [
            CallTarget::Function(1),
            CallTarget::Function(0),
            CallTarget::Function(0)
        ]
    );
}

// ====== test_ir_preserves_checked_negation_for_non_literal_operands ====== //
#[test]
fn test_ir_preserves_checked_negation_for_non_literal_operands() {
    let program = lower_program("int main() { int numero = -32768; int opposto = -numero; }");
    assert!(matches!(
        program.expressions[2].kind,
        ExpressionKind::CheckedNegate(1)
    ));
}
