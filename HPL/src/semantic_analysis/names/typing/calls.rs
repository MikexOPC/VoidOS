use super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind, Function};
use crate::diagnostics::SemanticError;
use crate::semantic_analysis::buffer_operations::find_buffer_operation;
use crate::semantic_analysis::declarations::is_deferred_call;

impl<'program> Resolver<'program, '_> {
    // ====== resolve_function ====== //
    pub fn resolve_function(&self, name: &str) -> Option<&'program Function> {
        if is_deferred_call(name) {
            return None;
        }
        self.signatures.get(name).copied().flatten()
    }

    // ====== read_argument_type ====== //
    pub fn read_argument_type(
        &self,
        name: &str,
        index: usize,
        argument: ExpressionId,
    ) -> ExpressionType {
        if let Some(operation) = find_buffer_operation(name) {
            return operation
                .parameters
                .get(index)
                .map_or(ExpressionType::Unresolved, |parameter| parameter.1);
        }
        if ExpressionType::classify_text_parser(name).is_some() {
            return ExpressionType::String;
        }
        if let Some(destination) = ExpressionType::classify_integer_conversion(name)
            .or_else(|| ExpressionType::classify_float_conversion(name))
        {
            return self.read_conversion_operand_type(argument, destination);
        }
        if let Some(identifier) = self.structs.find(name) {
            return self
                .structs
                .read_entry(identifier)
                .fields
                .get(index)
                .map_or(ExpressionType::Unresolved, |field| field.field_type);
        }
        self.resolve_function(name)
            .and_then(|function| function.parameters.get(index))
            .map_or(ExpressionType::Unresolved, |parameter| {
                self.declared_type(&parameter.declared_type)
            })
    }

    // ====== classify_call ====== //
    pub fn classify_call(
        &mut self,
        identifier: ExpressionId,
        expected: ExpressionType,
    ) -> ExpressionType {
        let span = self.program.expressions[identifier].span;
        let ExpressionKind::Call { name, arguments } = &self.program.expressions[identifier].kind
        else {
            return ExpressionType::Unresolved;
        };
        if name == "getline" {
            return self.classify_input_call(arguments);
        }
        if !self.check_argument_accesses(name, arguments) || !self.check_argument_values(arguments)
        {
            return ExpressionType::Unresolved;
        }
        if name == "print" {
            return ExpressionType::Void;
        }
        if matches!(
            name.as_str(),
            "list_new" | "list_push" | "list_pop" | "list_len"
        ) {
            return self.classify_list_call(name, arguments, expected, span);
        }
        if let Some(operation) = find_buffer_operation(name) {
            return self.classify_buffer_call(operation, arguments);
        }
        if let Some(destination) = ExpressionType::classify_text_parser(name) {
            return self.classify_text_parser_call(arguments, destination);
        }
        if let Some(destination) = ExpressionType::classify_integer_conversion(name)
            .or_else(|| ExpressionType::classify_float_conversion(name))
        {
            return self.classify_conversion(arguments, destination);
        }
        if let Some(identifier) = self.structs.find(name) {
            return self.classify_constructor_call(identifier, arguments);
        }
        self.classify_function_call(name, arguments)
    }

    // ====== classify_function_call ====== //
    fn classify_function_call(&mut self, name: &str, arguments: &[ExpressionId]) -> ExpressionType {
        let Some(function) = self.resolve_function(name) else {
            return ExpressionType::Unresolved;
        };
        if function.parameters.len() != arguments.len() {
            return ExpressionType::Unresolved;
        }
        if !self.check_argument_types(arguments, function) {
            return ExpressionType::Unresolved;
        }
        self.declared_type(&function.return_type)
    }

    // ====== check_argument_values ====== //
    fn check_argument_values(&mut self, arguments: &[ExpressionId]) -> bool {
        for &argument in arguments {
            if self.expression_types[argument] == ExpressionType::Void {
                self.report_error(
                    SemanticError::VoidValue,
                    self.program.expressions[argument].span,
                );
                return false;
            }
        }
        true
    }

    // ====== check_argument_types ====== //
    fn check_argument_types(&mut self, arguments: &[ExpressionId], function: &Function) -> bool {
        let error_count = self.diagnostics.len();
        for (&argument, parameter) in arguments.iter().zip(&function.parameters) {
            let expected = self.declared_type(&parameter.declared_type);
            self.check_type_compatibility(
                self.expression_types[argument],
                expected,
                self.program.expressions[argument].span,
            );
        }
        if self.diagnostics.len() != error_count
            || arguments
                .iter()
                .any(|&argument| self.expression_types[argument] == ExpressionType::Unresolved)
        {
            return false;
        }
        true
    }
}
