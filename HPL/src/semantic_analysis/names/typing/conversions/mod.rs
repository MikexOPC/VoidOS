use super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::ExpressionId;
use crate::diagnostics::SemanticError;
use crate::integer_kind::IntegerKind;

impl Resolver<'_, '_> {
    // ====== classify_text_parser_call ====== //
    pub fn classify_text_parser_call(
        &mut self,
        arguments: &[ExpressionId],
        destination: ExpressionType,
    ) -> ExpressionType {
        let [argument] = arguments else {
            return ExpressionType::Unresolved;
        };
        let actual = self.expression_types[*argument];
        if actual == ExpressionType::String {
            return destination;
        }
        self.check_type_compatibility(
            actual,
            ExpressionType::String,
            self.program.expressions[*argument].span,
        );
        ExpressionType::Unresolved
    }

    // ====== read_conversion_operand_type ====== //
    pub fn read_conversion_operand_type(
        &self,
        argument: ExpressionId,
        destination: ExpressionType,
    ) -> ExpressionType {
        let hint = self.type_hints[argument];
        if hint.is_numeric() || hint == ExpressionType::Char {
            return hint;
        }
        destination
    }

    // ====== classify_conversion ====== //
    pub fn classify_conversion(
        &mut self,
        arguments: &[ExpressionId],
        destination: ExpressionType,
    ) -> ExpressionType {
        let [argument] = arguments else {
            return ExpressionType::Unresolved;
        };
        let actual = self.expression_types[*argument];
        if is_valid_conversion(actual, destination) {
            return destination;
        }
        if actual != ExpressionType::Unresolved {
            self.report_error(
                SemanticError::TypeMismatch,
                self.program.expressions[*argument].span,
            );
        }
        ExpressionType::Unresolved
    }
}

// ====== is_valid_conversion ====== //
fn is_valid_conversion(actual: ExpressionType, destination: ExpressionType) -> bool {
    if destination.is_float() {
        return actual.is_numeric();
    }
    if destination.is_integer() {
        if actual.is_numeric() {
            return true;
        }
        return actual == ExpressionType::Char
            && destination == ExpressionType::Integer(IntegerKind::U32);
    }
    false
}
mod typed_input;
