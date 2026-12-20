use super::super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::ExpressionId;
use crate::diagnostics::{SemanticError, Span};
use crate::integer_kind::DEFAULT_INTEGER_KIND;
use crate::semantic_analysis::buffer_operations::BufferOperation;

impl Resolver<'_, '_> {
    // ====== classify_buffer_call ====== //
    pub fn classify_buffer_call(
        &mut self,
        operation: &BufferOperation,
        arguments: &[ExpressionId],
    ) -> ExpressionType {
        if operation.parameters.len() != arguments.len() {
            return ExpressionType::Unresolved;
        }
        let error_count = self.diagnostics.len();
        for (&argument, &(_, expected)) in arguments.iter().zip(operation.parameters) {
            self.check_type_compatibility(
                self.expression_types[argument],
                expected,
                self.program.expressions[argument].span,
            );
        }
        let has_unresolved = arguments
            .iter()
            .any(|&argument| self.expression_types[argument] == ExpressionType::Unresolved);
        if self.diagnostics.len() != error_count || has_unresolved {
            return ExpressionType::Unresolved;
        }
        operation.result
    }

    // ====== classify_list_call ====== //
    pub fn classify_list_call(
        &mut self,
        name: &str,
        arguments: &[ExpressionId],
        expected: ExpressionType,
        span: Span,
    ) -> ExpressionType {
        match name {
            "list_new" => {
                if !arguments.is_empty() {
                    return ExpressionType::Unresolved;
                }
                if matches!(expected, ExpressionType::List(_)) {
                    expected
                } else {
                    self.report_error(SemanticError::TypeMismatch, span);
                    ExpressionType::Unresolved
                }
            }
            "list_len" => {
                let Some(&list_arg) = arguments.first() else {
                    return ExpressionType::Unresolved;
                };
                match self.expression_types[list_arg] {
                    ExpressionType::List(_) => ExpressionType::Integer(DEFAULT_INTEGER_KIND),
                    ExpressionType::Unresolved => ExpressionType::Unresolved,
                    _ => {
                        self.report_error(
                            SemanticError::TypeMismatch,
                            self.program.expressions[list_arg].span,
                        );
                        ExpressionType::Unresolved
                    }
                }
            }
            "list_pop" => {
                let Some(&list_arg) = arguments.first() else {
                    return ExpressionType::Unresolved;
                };
                match self.expression_types[list_arg] {
                    ExpressionType::List(element) => element.to_expression_type(),
                    ExpressionType::Unresolved => ExpressionType::Unresolved,
                    _ => {
                        self.report_error(
                            SemanticError::TypeMismatch,
                            self.program.expressions[list_arg].span,
                        );
                        ExpressionType::Unresolved
                    }
                }
            }
            "list_push" => {
                if arguments.len() != 2 {
                    return ExpressionType::Unresolved;
                }
                let list_arg = arguments[0];
                let value_arg = arguments[1];
                match self.expression_types[list_arg] {
                    ExpressionType::List(element) => {
                        self.check_type_compatibility(
                            self.expression_types[value_arg],
                            element.to_expression_type(),
                            self.program.expressions[value_arg].span,
                        );
                        ExpressionType::Void
                    }
                    ExpressionType::Unresolved => ExpressionType::Unresolved,
                    _ => {
                        self.report_error(
                            SemanticError::TypeMismatch,
                            self.program.expressions[list_arg].span,
                        );
                        ExpressionType::Unresolved
                    }
                }
            }
            _ => ExpressionType::Unresolved,
        }
    }
}
