use super::super::bindings::Binding;
use super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::{ExpressionId, ParameterAccess, VariableDeclaration};
use crate::diagnostics::{SemanticError, Span};

impl<'program> Resolver<'program, '_> {
    // ====== check_variable_declaration ====== //
    pub fn check_variable_declaration(
        &mut self,
        binding: &'program VariableDeclaration,
        span: Span,
    ) {
        self.check_known_type(&binding.declared_type, span);
        let declared_binding = Binding {
            is_constant: binding.is_constant,
            expression_type: self.declared_type(&binding.declared_type),
            access: ParameterAccess::Value,
        };
        self.check_typed_expression(binding.initializer, declared_binding.expression_type);
        self.declare_name(&binding.name, declared_binding, span);
    }

    // ====== check_assignment ====== //
    pub fn check_assignment(&mut self, name: &str, value: ExpressionId, span: Span) {
        self.check_modification(name, span);
        self.check_reference_assignment(name, span);
        let expected = self
            .bindings
            .resolve_binding(name)
            .map_or(ExpressionType::Unresolved, |binding| {
                binding.expression_type
            });
        self.check_typed_expression(value, expected);
    }

    // ====== check_typed_expression ====== //
    pub fn check_typed_expression(&mut self, identifier: ExpressionId, expected: ExpressionType) {
        let actual = self.visit_expression(identifier, expected);
        self.check_type_compatibility(actual, expected, self.program.expressions[identifier].span);
    }

    // ====== check_type_compatibility ====== //
    pub fn check_type_compatibility(
        &mut self,
        actual: ExpressionType,
        expected: ExpressionType,
        span: Span,
    ) {
        if expected == ExpressionType::Void || actual == ExpressionType::Unresolved {
            return;
        }
        if actual == ExpressionType::Void {
            self.report_error(SemanticError::VoidValue, span);
            return;
        }
        if matches!(
            expected,
            ExpressionType::Unresolved | ExpressionType::NonBoolean
        ) {
            return;
        }
        if actual != expected {
            self.report_error(SemanticError::TypeMismatch, span);
        }
    }

    // ====== check_increment ====== //
    pub fn check_increment(&mut self, name: &str, span: Span) {
        self.check_modification(name, span);
        if self.bindings.resolve_binding(name).is_some_and(|binding| {
            matches!(
                binding.expression_type,
                ExpressionType::Boolean
                    | ExpressionType::String
                    | ExpressionType::Float(_)
                    | ExpressionType::Char
                    | ExpressionType::Enum(_)
            ) || binding.expression_type.is_composite()
        }) {
            self.report_error(SemanticError::OperatorTypes, span);
        }
    }
}
