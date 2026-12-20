use super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::diagnostics::SemanticError;

impl Resolver<'_, '_> {
    // ====== classify_binary ====== //
    pub fn classify_binary(&mut self, identifier: ExpressionId) -> ExpressionType {
        let ExpressionKind::Binary {
            operator,
            left,
            right,
        } = &self.program.expressions[identifier].kind
        else {
            return ExpressionType::Unresolved;
        };
        if matches!(operator.as_str(), "&&" | "||") {
            return self.classify_logical(*left, *right);
        }
        self.classify_numeric_binary(identifier)
    }

    // ====== classify_numeric_binary ====== //
    fn classify_numeric_binary(&mut self, identifier: ExpressionId) -> ExpressionType {
        let ExpressionKind::Binary {
            operator,
            left,
            right,
        } = &self.program.expressions[identifier].kind
        else {
            return ExpressionType::Unresolved;
        };
        if !self.check_value_operand(*left) || !self.check_value_operand(*right) {
            return ExpressionType::Unresolved;
        }
        let left_type = self.expression_types[*left];
        let right_type = self.expression_types[*right];
        if left_type.is_deferred() || right_type.is_deferred() {
            return ExpressionType::Unresolved;
        }
        if is_invalid_operand_pair(left_type, right_type, operator) {
            self.report_error(
                SemanticError::OperatorTypes,
                self.program.expressions[identifier].span,
            );
            return ExpressionType::Unresolved;
        }
        if matches!(operator.as_str(), "==" | "!=" | "<" | ">" | "<=" | ">=") {
            return ExpressionType::Boolean;
        }
        left_type
    }

    // ====== classify_logical ====== //
    fn classify_logical(&mut self, left: ExpressionId, right: ExpressionId) -> ExpressionType {
        let is_left_valid = self.check_logical_operand(left);
        let is_right_valid = self.check_logical_operand(right);
        if is_left_valid && is_right_valid {
            return ExpressionType::Boolean;
        }
        ExpressionType::Unresolved
    }

    // ====== classify_negation ====== //
    pub fn classify_negation(
        &mut self,
        identifier: ExpressionId,
        child: ExpressionId,
    ) -> ExpressionType {
        if !self.check_value_operand(child) {
            return ExpressionType::Unresolved;
        }
        let actual = self.expression_types[child];
        if actual.is_float() {
            return actual;
        }
        if is_unnegatable(actual) {
            self.report_error(
                SemanticError::OperatorTypes,
                self.program.expressions[identifier].span,
            );
            return ExpressionType::Unresolved;
        }
        let Some(kind) = actual.read_integer_kind() else {
            return ExpressionType::Unresolved;
        };
        if !kind.is_signed() {
            self.report_error(
                SemanticError::OperatorTypes,
                self.program.expressions[identifier].span,
            );
            return ExpressionType::Unresolved;
        }
        actual
    }

    // ====== classify_logical_not ====== //
    pub fn classify_logical_not(&mut self, child: ExpressionId) -> ExpressionType {
        if self.check_logical_operand(child) {
            return ExpressionType::Boolean;
        }
        ExpressionType::Unresolved
    }

    // ====== classify_bitwise_not ====== //
    pub fn classify_bitwise_not(
        &mut self,
        identifier: ExpressionId,
        child: ExpressionId,
    ) -> ExpressionType {
        if !self.check_value_operand(child) {
            return ExpressionType::Unresolved;
        }
        let actual = self.expression_types[child];
        if actual.is_deferred() {
            return ExpressionType::Unresolved;
        }
        if actual.is_integer() {
            return actual;
        }
        self.report_error(
            SemanticError::OperatorTypes,
            self.program.expressions[identifier].span,
        );
        ExpressionType::Unresolved
    }

    // ====== check_value_operand ====== //
    fn check_value_operand(&mut self, identifier: ExpressionId) -> bool {
        if self.expression_types[identifier] != ExpressionType::Void {
            return true;
        }
        self.report_error(
            SemanticError::VoidValue,
            self.program.expressions[identifier].span,
        );
        false
    }

    // ====== check_logical_operand ====== //
    fn check_logical_operand(&mut self, identifier: ExpressionId) -> bool {
        if !self.check_value_operand(identifier) {
            return false;
        }
        let actual = self.expression_types[identifier];
        if actual.is_numeric()
            || actual.is_composite()
            || matches!(
                actual,
                ExpressionType::NonBoolean
                    | ExpressionType::String
                    | ExpressionType::Char
                    | ExpressionType::Enum(_)
            )
        {
            self.report_error(
                SemanticError::NonBooleanOperand,
                self.program.expressions[identifier].span,
            );
        }
        actual == ExpressionType::Boolean
    }

    // ====== check_condition ====== //
    pub fn check_condition(&mut self, identifier: ExpressionId) {
        let actual = self.visit_expression(identifier, ExpressionType::Boolean);
        if actual == ExpressionType::Void {
            self.report_error(
                SemanticError::VoidValue,
                self.program.expressions[identifier].span,
            );
        } else if actual.is_numeric()
            || actual.is_composite()
            || matches!(
                actual,
                ExpressionType::NonBoolean
                    | ExpressionType::String
                    | ExpressionType::Char
                    | ExpressionType::Enum(_)
            )
        {
            self.report_error(
                SemanticError::NonBooleanCondition,
                self.program.expressions[identifier].span,
            );
        }
    }
}

// ====== is_invalid_operand_pair ====== //
fn is_invalid_operand_pair(left: ExpressionType, right: ExpressionType, operator: &str) -> bool {
    if left != right || left.is_composite() {
        return true;
    }
    if matches!(operator, "==" | "!=") {
        return false;
    }
    if matches!(operator, "<" | ">" | "<=" | ">=") {
        return !left.is_numeric() && left != ExpressionType::Char;
    }
    if matches!(operator, "%" | "&" | "|" | "^" | "<<" | ">>") {
        return !left.is_integer();
    }
    !left.is_numeric()
}

// ====== is_unnegatable ====== //
fn is_unnegatable(actual: ExpressionType) -> bool {
    actual.is_composite()
        || matches!(
            actual,
            ExpressionType::Boolean
                | ExpressionType::String
                | ExpressionType::Char
                | ExpressionType::Enum(_)
        )
}
