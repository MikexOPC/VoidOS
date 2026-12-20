use super::super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::{AssignStep, ExpressionId, ExpressionKind, ParameterAccess};
use crate::diagnostics::{SemanticError, Span};
use crate::integer_kind::DEFAULT_INTEGER_KIND;
use crate::semantic_analysis::{ArrayElementType, MAXIMUM_ARRAY_LENGTH};

impl Resolver<'_, '_> {
    // ====== classify_array_literal ====== //
    pub fn classify_array_literal(
        &mut self,
        elements: &[ExpressionId],
        expected: ExpressionType,
        span: Span,
    ) -> ExpressionType {
        if let ExpressionType::Array { element, length } = expected {
            if elements.len() != length {
                self.report_error(SemanticError::ArrayLiteralLengthMismatch, span);
            }
            let expected_element = element.to_expression_type();
            for &item in elements {
                self.check_type_compatibility(
                    self.expression_types[item],
                    expected_element,
                    self.program.expressions[item].span,
                );
            }
            return expected;
        }
        let Some(&first) = elements.first() else {
            self.report_error(SemanticError::ArrayLengthOutOfRange, span);
            return ExpressionType::Unresolved;
        };
        if elements.len() > MAXIMUM_ARRAY_LENGTH {
            self.report_error(SemanticError::ArrayLengthOutOfRange, span);
            return ExpressionType::Unresolved;
        }
        let first_type = self.expression_types[first];
        for &item in &elements[1..] {
            self.check_type_compatibility(
                self.expression_types[item],
                first_type,
                self.program.expressions[item].span,
            );
        }
        self.build_inferred_array_type(first_type, elements.len(), span)
    }

    // ====== classify_array_repeat ====== //
    pub fn classify_array_repeat(
        &mut self,
        value: ExpressionId,
        count_text: &str,
        expected: ExpressionType,
        span: Span,
    ) -> ExpressionType {
        let count = count_text.parse::<usize>().ok();
        let Some(length) = count.filter(|size| (1..=MAXIMUM_ARRAY_LENGTH).contains(size)) else {
            self.report_error(SemanticError::ArrayLengthOutOfRange, span);
            return ExpressionType::Unresolved;
        };
        if let ExpressionType::Array {
            element,
            length: expected_length,
        } = expected
        {
            if length != expected_length {
                self.report_error(SemanticError::ArrayLiteralLengthMismatch, span);
            }
            self.check_type_compatibility(
                self.expression_types[value],
                element.to_expression_type(),
                self.program.expressions[value].span,
            );
            return expected;
        }
        self.build_inferred_array_type(self.expression_types[value], length, span)
    }

    // ====== build_inferred_array_type ====== //
    fn build_inferred_array_type(
        &mut self,
        element_type: ExpressionType,
        length: usize,
        span: Span,
    ) -> ExpressionType {
        if element_type == ExpressionType::Unresolved {
            return ExpressionType::Unresolved;
        }
        let Some(element) = ArrayElementType::from_expression_type(element_type) else {
            self.report_error(SemanticError::UnsupportedArrayElement, span);
            return ExpressionType::Unresolved;
        };
        if !self.structs.is_copyable_type(element_type) {
            self.report_error(SemanticError::UnsupportedArrayElement, span);
            return ExpressionType::Unresolved;
        }
        ExpressionType::Array { element, length }
    }

    // ====== classify_index_access ====== //
    pub fn classify_index_access(
        &mut self,
        array: ExpressionId,
        index: ExpressionId,
        span: Span,
    ) -> ExpressionType {
        let array_type = self.read_indexed_array_type(array);
        self.check_array_index_type(index);
        self.read_array_element_type(array_type, span)
    }

    // ====== read_indexed_array_type ====== //
    fn read_indexed_array_type(&mut self, array: ExpressionId) -> ExpressionType {
        if let ExpressionKind::Name(name) = &self.program.expressions[array].kind {
            let root_span = self.program.expressions[array].span;
            self.check_reference(name, root_span);
            let binding_type = self
                .bindings
                .resolve_binding(name)
                .map_or(ExpressionType::Unresolved, |binding| {
                    binding.expression_type
                });
            self.expression_types[array] = binding_type;
            return binding_type;
        }
        self.expression_types[array]
    }

    // ====== check_array_index_type ====== //
    fn check_array_index_type(&mut self, index: ExpressionId) {
        let actual = self.expression_types[index];
        let expected = ExpressionType::Integer(DEFAULT_INTEGER_KIND);
        if actual == ExpressionType::Unresolved || actual == expected {
            return;
        }
        let span = self.program.expressions[index].span;
        self.report_error(SemanticError::ArrayIndexType, span);
    }

    // ====== read_array_element_type ====== //
    fn read_array_element_type(&mut self, owner: ExpressionType, span: Span) -> ExpressionType {
        match owner {
            ExpressionType::Array { element, .. } | ExpressionType::List(element) => {
                element.to_expression_type()
            }
            ExpressionType::Unresolved | ExpressionType::NonBoolean => ExpressionType::Unresolved,
            _ => {
                self.report_error(SemanticError::IndexNonArray, span);
                ExpressionType::Unresolved
            }
        }
    }

    // ====== check_path_assignment ====== //
    pub fn check_path_assignment(
        &mut self,
        name: &str,
        steps: &[AssignStep],
        value: ExpressionId,
        span: Span,
    ) {
        self.check_modification(name, span);
        let is_shared_reference = self
            .bindings
            .resolve_binding(name)
            .is_some_and(|binding| binding.access == ParameterAccess::Shared);
        if is_shared_reference {
            self.report_error(SemanticError::ModifyConstant, span);
        }
        let mut current_type = self
            .bindings
            .resolve_binding(name)
            .map_or(ExpressionType::Unresolved, |binding| {
                binding.expression_type
            });
        for step in steps {
            current_type = match step {
                AssignStep::Field(field) => self.read_field_type_checked(current_type, field, span),
                AssignStep::Index(index) => {
                    self.visit_expression(*index, ExpressionType::Integer(DEFAULT_INTEGER_KIND));
                    self.check_array_index_type(*index);
                    self.read_array_element_type(current_type, span)
                }
            };
        }
        self.check_typed_expression(value, current_type);
    }
}
