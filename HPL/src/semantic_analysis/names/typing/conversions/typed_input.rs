use super::super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::diagnostics::{SemanticError, Span};

impl Resolver<'_, '_> {
    // ====== classify_input_access ====== //
    pub fn classify_input_access(&mut self, name: &str, span: Span) -> ExpressionType {
        self.check_modification(name, span);
        match self.bindings.resolve_binding(name) {
            Some(binding) if !binding.is_constant => binding.expression_type,
            _ => ExpressionType::Unresolved,
        }
    }

    // ====== classify_input_call ====== //
    pub fn classify_input_call(&mut self, arguments: &[ExpressionId]) -> ExpressionType {
        if arguments.is_empty() {
            return ExpressionType::String;
        }
        let [argument] = arguments else {
            return ExpressionType::Unresolved;
        };
        let expression = &self.program.expressions[*argument];
        if !matches!(expression.kind, ExpressionKind::MutableAccess(_)) {
            self.report_error(SemanticError::InputDestination, expression.span);
            return ExpressionType::Unresolved;
        }
        let destination = self.expression_types[*argument];
        if destination == ExpressionType::Unresolved {
            return destination;
        }
        if !destination.is_integer() && destination != ExpressionType::String {
            self.report_error(SemanticError::InputDestinationType, expression.span);
            return ExpressionType::Unresolved;
        }
        ExpressionType::Void
    }
}
