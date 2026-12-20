mod arrays;
mod buffers;
mod conflicts;
mod fields;
use super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind, ParameterAccess};
use crate::diagnostics::{SemanticError, Span};
use crate::semantic_analysis::buffer_operations::find_buffer_operation;
use crate::semantic_analysis::declarations::is_deferred_call;

enum ArgumentForm {
    Value,
    Shared,
    Exclusive,
    ExclusiveOfShared,
    Forwarded(ParameterAccess),
}

impl Resolver<'_, '_> {
    // ====== read_parameter_contract ====== //
    pub fn read_parameter_contract(
        &self,
        name: &str,
        index: usize,
    ) -> Option<(ParameterAccess, ExpressionType)> {
        if let Some(operation) = find_buffer_operation(name) {
            return operation.parameters.get(index).copied();
        }
        if name == "list_len" && index == 0 {
            return Some((ParameterAccess::Shared, ExpressionType::Unresolved));
        }
        if name == "list_pop" && index == 0 {
            return Some((ParameterAccess::Exclusive, ExpressionType::Unresolved));
        }
        if name == "list_push" {
            return match index {
                0 => Some((ParameterAccess::Exclusive, ExpressionType::Unresolved)),
                1 => Some((ParameterAccess::Value, ExpressionType::Unresolved)),
                _ => None,
            };
        }
        if let Some(identifier) = self.structs.find(name) {
            return self
                .structs
                .read_entry(identifier)
                .fields
                .get(index)
                .map(|field| (ParameterAccess::Value, field.field_type));
        }
        if is_deferred_call(name) {
            return None;
        }
        let parameter = self.resolve_function(name)?.parameters.get(index)?;
        let expected = self.declared_type(&parameter.declared_type);
        Some((parameter.access, expected))
    }

    // ====== check_argument_accesses ====== //
    pub fn check_argument_accesses(&mut self, name: &str, arguments: &[ExpressionId]) -> bool {
        let mut is_valid = true;
        for (index, &argument) in arguments.iter().enumerate() {
            let expected = self
                .read_parameter_contract(name, index)
                .map_or(ParameterAccess::Value, |contract| contract.0);
            is_valid &= self.check_argument_form(argument, expected);
        }
        is_valid && self.check_argument_conflicts(arguments)
    }

    // ====== check_argument_form ====== //
    fn check_argument_form(&mut self, argument: ExpressionId, expected: ParameterAccess) -> bool {
        use ParameterAccess::{Exclusive, Shared, Value};
        let error = match (expected, self.read_argument_form(argument)) {
            (Value, ArgumentForm::Value)
            | (Shared, ArgumentForm::Shared | ArgumentForm::Forwarded(_))
            | (Exclusive, ArgumentForm::Exclusive | ArgumentForm::Forwarded(Exclusive)) => None,
            (Value, ArgumentForm::Shared | ArgumentForm::Exclusive) => {
                Some(SemanticError::MutableAccessContext)
            }
            (Value, ArgumentForm::Forwarded(_)) => Some(SemanticError::ReferenceAsValue),
            _ => Some(SemanticError::ReferenceArgumentMismatch),
        };
        let Some(error) = error else {
            return true;
        };
        self.report_error(error, self.program.expressions[argument].span);
        false
    }

    // ====== read_argument_form ====== //
    fn read_argument_form(&self, argument: ExpressionId) -> ArgumentForm {
        match &self.program.expressions[argument].kind {
            ExpressionKind::SharedAccess(_) | ExpressionKind::SharedFieldAccess { .. } => {
                ArgumentForm::Shared
            }
            ExpressionKind::MutableAccess(name)
            | ExpressionKind::MutableFieldAccess { name, .. } => self.read_exclusive_form(name),
            ExpressionKind::Name(name) => match self.bindings.resolve_binding(name) {
                Some(binding) if binding.access != ParameterAccess::Value => {
                    ArgumentForm::Forwarded(binding.access)
                }
                _ => ArgumentForm::Value,
            },
            _ => ArgumentForm::Value,
        }
    }

    // ====== read_exclusive_form ====== //
    fn read_exclusive_form(&self, name: &str) -> ArgumentForm {
        match self
            .bindings
            .resolve_binding(name)
            .map(|binding| binding.access)
        {
            Some(ParameterAccess::Shared) => ArgumentForm::ExclusiveOfShared,
            _ => ArgumentForm::Exclusive,
        }
    }

    // ====== classify_name ====== //
    pub fn classify_name(
        &mut self,
        identifier: ExpressionId,
        name: &str,
        span: Span,
    ) -> ExpressionType {
        self.check_reference(name, span);
        self.check_reference_value(identifier, name, span);
        self.bindings
            .resolve_binding(name)
            .map_or(ExpressionType::Unresolved, |binding| {
                binding.expression_type
            })
    }

    // ====== classify_shared_access ====== //
    pub fn classify_shared_access(&mut self, name: &str, span: Span) -> ExpressionType {
        self.check_reference(name, span);
        self.bindings
            .resolve_binding(name)
            .map_or(ExpressionType::Unresolved, |binding| {
                binding.expression_type
            })
    }

    // ====== check_reference_value ====== //
    pub fn check_reference_value(&mut self, identifier: ExpressionId, name: &str, span: Span) {
        let is_reference = self
            .bindings
            .resolve_binding(name)
            .is_some_and(|binding| binding.access != ParameterAccess::Value);
        if is_reference && !self.direct_call_arguments.contains(&identifier) {
            self.report_error(SemanticError::ReferenceAsValue, span);
        }
    }

    // ====== check_reference_assignment ====== //
    pub fn check_reference_assignment(&mut self, name: &str, span: Span) {
        let is_reference = self
            .bindings
            .resolve_binding(name)
            .is_some_and(|binding| binding.access != ParameterAccess::Value);
        if is_reference {
            self.report_error(SemanticError::ReferenceAsValue, span);
        }
    }
}
