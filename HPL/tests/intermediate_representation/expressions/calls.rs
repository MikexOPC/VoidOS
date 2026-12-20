use super::super::lower_program;
use language_compiler::integer_kind::IntegerKind;
use language_compiler::intermediate_representation::{BuiltinFunction, CallTarget, ExpressionKind};

// ====== test_ir_resolves_all_supported_builtin_calls ====== //
#[test]
fn test_ir_resolves_all_supported_builtin_calls() {
    let program = lower_program(
        r#"int main() { int numero = 0; getline(&let numero); string testo = getline();
        int largo: i64 = i64(numero); int copia = int(largo); i16(copia); u8(copia); parse_int(testo); parse_i64(testo); parse_u32(testo); print("%d", numero); }"#,
    );
    let targets: Vec<_> = program
        .expressions
        .iter()
        .filter_map(|expression| match expression.kind {
            ExpressionKind::Call {
                target: CallTarget::Builtin(builtin),
                ..
            } => Some(builtin),
            _ => None,
        })
        .collect();
    assert_eq!(
        targets,
        [
            BuiltinFunction::ReadInto,
            BuiltinFunction::ReadLine,
            BuiltinFunction::ConvertInteger(IntegerKind::I64),
            BuiltinFunction::ConvertInteger(IntegerKind::I32),
            BuiltinFunction::ConvertInteger(IntegerKind::I16),
            BuiltinFunction::ConvertInteger(IntegerKind::U8),
            BuiltinFunction::ParseInteger(IntegerKind::I32),
            BuiltinFunction::ParseInteger(IntegerKind::I64),
            BuiltinFunction::ParseInteger(IntegerKind::U32),
            BuiltinFunction::Print
        ]
    );
}
