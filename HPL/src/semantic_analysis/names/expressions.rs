use super::{Resolver, expression_type::ExpressionType, typing::TypeContext};
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::integer_kind::DEFAULT_INTEGER_KIND;

enum ExpressionWork {
    Read(ExpressionId, TypeContext),
    Finish(ExpressionId, TypeContext),
}

impl Resolver<'_, '_> {
    // ====== visit_expression ====== //
    pub fn visit_expression(
        &mut self,
        identifier: ExpressionId,
        expected: ExpressionType,
    ) -> ExpressionType {
        self.infer_type_hints(identifier);
        let mut pending = vec![ExpressionWork::Read(
            identifier,
            TypeContext::for_type(expected),
        )];
        while let Some(work) = pending.pop() {
            if self.diagnostics.len() >= self.maximum_errors {
                return ExpressionType::Unresolved;
            }
            match work {
                ExpressionWork::Read(child, context) => {
                    self.schedule_expression(child, context, &mut pending)
                }
                ExpressionWork::Finish(child, context) => {
                    self.expression_types[child] = self.classify_expression(child, context);
                }
            }
        }
        self.expression_types[identifier]
    }

    // ====== schedule_expression ====== //
    fn schedule_expression(
        &self,
        identifier: ExpressionId,
        context: TypeContext,
        pending: &mut Vec<ExpressionWork>,
    ) {
        pending.push(ExpressionWork::Finish(identifier, context));
        match &self.program.expressions[identifier].kind {
            ExpressionKind::Negate(child) => {
                let child_context = self.create_negation_context(*child, context.expected);
                pending.push(ExpressionWork::Read(*child, child_context));
            }
            ExpressionKind::LogicalNot(child) => {
                pending.push(ExpressionWork::Read(
                    *child,
                    TypeContext::for_type(ExpressionType::Boolean),
                ));
            }
            ExpressionKind::BitwiseNot(child) => {
                let expected = if context.expected.is_integer() {
                    context.expected
                } else {
                    self.type_hints[*child]
                };
                pending.push(ExpressionWork::Read(
                    *child,
                    TypeContext::for_type(expected),
                ));
            }
            ExpressionKind::Binary { left, right, .. } => {
                let child_context =
                    TypeContext::for_type(self.select_operand_type(identifier, context.expected));
                pending.push(ExpressionWork::Read(*right, child_context));
                pending.push(ExpressionWork::Read(*left, child_context));
            }
            ExpressionKind::Call { name, arguments } => {
                self.schedule_arguments(name, arguments, pending)
            }
            ExpressionKind::ArrayLiteral(elements) => {
                let item_type = match context.expected {
                    ExpressionType::Array { element, .. } => element.to_expression_type(),
                    _ => ExpressionType::Unresolved,
                };
                for &item in elements.iter().rev() {
                    pending.push(ExpressionWork::Read(item, TypeContext::for_type(item_type)));
                }
            }
            ExpressionKind::ArrayRepeat { value, .. } => {
                let item_type = match context.expected {
                    ExpressionType::Array { element, .. } => element.to_expression_type(),
                    _ => ExpressionType::Unresolved,
                };
                pending.push(ExpressionWork::Read(
                    *value,
                    TypeContext::for_type(item_type),
                ));
            }
            ExpressionKind::IndexAccess { array, index } => {
                let index_type = ExpressionType::Integer(DEFAULT_INTEGER_KIND);
                pending.push(ExpressionWork::Read(
                    *index,
                    TypeContext::for_type(index_type),
                ));
                if !matches!(
                    self.program.expressions[*array].kind,
                    ExpressionKind::Name(_)
                ) {
                    pending.push(ExpressionWork::Read(
                        *array,
                        TypeContext::for_type(ExpressionType::Unresolved),
                    ));
                }
            }
            ExpressionKind::FieldAccess { object, .. }
                if !matches!(
                    self.program.expressions[*object].kind,
                    ExpressionKind::Name(_) | ExpressionKind::FieldAccess { .. }
                ) =>
            {
                pending.push(ExpressionWork::Read(
                    *object,
                    TypeContext::for_type(ExpressionType::Unresolved),
                ));
            }
            _ => {}
        }
    }

    // ====== create_negation_context ====== //
    fn create_negation_context(
        &self,
        child: ExpressionId,
        expected: ExpressionType,
    ) -> TypeContext {
        let expected = if expected.is_numeric() {
            expected
        } else {
            self.type_hints[child]
        };
        let mut context = TypeContext::for_type(expected);
        context.is_negative_literal = matches!(
            self.program.expressions[child].kind,
            ExpressionKind::Integer(_)
        );
        context
    }

    // ====== schedule_arguments ====== //
    fn schedule_arguments(
        &self,
        name: &str,
        arguments: &[ExpressionId],
        pending: &mut Vec<ExpressionWork>,
    ) {
        for (index, &argument) in arguments.iter().enumerate().rev() {
            let expected = if name == "list_push" && index == 1 {
                arguments
                    .first()
                    .and_then(|&first| match self.type_hints[first] {
                        ExpressionType::List(element) => Some(element.to_expression_type()),
                        _ => None,
                    })
                    .unwrap_or(ExpressionType::Unresolved)
            } else {
                self.read_argument_type(name, index, argument)
            };
            pending.push(ExpressionWork::Read(
                argument,
                TypeContext::for_type(expected),
            ));
        }
    }

    // ====== classify_expression ====== //
    fn classify_expression(
        &mut self,
        identifier: ExpressionId,
        context: TypeContext,
    ) -> ExpressionType {
        let expression = &self.program.expressions[identifier];
        match &expression.kind {
            ExpressionKind::Boolean(_) => ExpressionType::Boolean,
            ExpressionKind::Integer(text) => {
                self.classify_integer_literal(text, context, expression.span)
            }
            ExpressionKind::Float(text) => {
                self.classify_float_literal(text, context, expression.span)
            }
            ExpressionKind::Char(_) => ExpressionType::Char,
            ExpressionKind::RawString(_) => ExpressionType::String,
            ExpressionKind::MutableAccess(name) => {
                self.classify_input_access(name, expression.span)
            }
            ExpressionKind::SharedAccess(name) => {
                self.classify_shared_access(name, expression.span)
            }
            ExpressionKind::FieldAccess { .. }
            | ExpressionKind::MutableFieldAccess { .. }
            | ExpressionKind::SharedFieldAccess { .. } => {
                self.classify_field_expression(identifier)
            }
            ExpressionKind::Name(name) => self.classify_name(identifier, name, expression.span),
            ExpressionKind::Negate(child) => self.classify_negation(identifier, *child),
            ExpressionKind::LogicalNot(child) => self.classify_logical_not(*child),
            ExpressionKind::BitwiseNot(child) => self.classify_bitwise_not(identifier, *child),
            ExpressionKind::Binary { .. } => self.classify_binary(identifier),
            ExpressionKind::Call { .. } => self.classify_call(identifier, context.expected),
            ExpressionKind::ArrayLiteral(elements) => {
                self.classify_array_literal(elements, context.expected, expression.span)
            }
            ExpressionKind::ArrayRepeat { value, count } => {
                self.classify_array_repeat(*value, count, context.expected, expression.span)
            }
            ExpressionKind::IndexAccess { array, index } => {
                self.classify_index_access(*array, *index, expression.span)
            }
        }
    }
}
