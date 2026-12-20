use super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind};
use crate::integer_kind::{DEFAULT_INTEGER_KIND, FloatKind};

impl Resolver<'_, '_> {
    // ====== infer_type_hints ====== //
    pub fn infer_type_hints(&mut self, identifier: ExpressionId) {
        let mut pending = vec![(identifier, false)];
        while let Some((child, is_finished)) = pending.pop() {
            if is_finished {
                self.type_hints[child] = self.infer_node_hint(child);
                continue;
            }
            pending.push((child, true));
            match &self.program.expressions[child].kind {
                ExpressionKind::Negate(operand)
                | ExpressionKind::LogicalNot(operand)
                | ExpressionKind::BitwiseNot(operand) => pending.push((*operand, false)),
                ExpressionKind::Binary { left, right, .. } => {
                    pending.push((*right, false));
                    pending.push((*left, false));
                }
                ExpressionKind::Call { arguments, .. } => {
                    pending.extend(arguments.iter().rev().map(|&argument| (argument, false)));
                }
                ExpressionKind::ArrayLiteral(elements) => {
                    pending.extend(elements.iter().rev().map(|&item| (item, false)));
                }
                ExpressionKind::ArrayRepeat { value, .. } => pending.push((*value, false)),
                ExpressionKind::IndexAccess { array, index } => {
                    pending.push((*index, false));
                    pending.push((*array, false));
                }
                ExpressionKind::FieldAccess { object, .. } => pending.push((*object, false)),
                _ => {}
            }
        }
    }

    // ====== infer_node_hint ====== //
    fn infer_node_hint(&self, identifier: ExpressionId) -> ExpressionType {
        match &self.program.expressions[identifier].kind {
            ExpressionKind::Boolean(_) => ExpressionType::Boolean,
            ExpressionKind::RawString(_) => ExpressionType::String,
            ExpressionKind::Char(_) => ExpressionType::Char,
            ExpressionKind::Name(name)
            | ExpressionKind::MutableAccess(name)
            | ExpressionKind::SharedAccess(name) => self
                .bindings
                .resolve_binding(name)
                .map_or(ExpressionType::Unresolved, |binding| {
                    binding.expression_type
                }),
            ExpressionKind::Negate(child) | ExpressionKind::BitwiseNot(child) => {
                self.type_hints[*child]
            }
            ExpressionKind::LogicalNot(_) => ExpressionType::Boolean,
            ExpressionKind::Binary {
                operator,
                left,
                right,
            } => self.infer_binary_hint(operator, *left, *right),
            ExpressionKind::Call { name, arguments } => {
                if name == "getline" && !arguments.is_empty() {
                    return ExpressionType::Void;
                }
                if name == "list_len" {
                    return ExpressionType::Integer(DEFAULT_INTEGER_KIND);
                }
                if name == "list_pop" {
                    return arguments
                        .first()
                        .and_then(|&arg| match self.type_hints[arg] {
                            ExpressionType::List(element) => Some(element.to_expression_type()),
                            _ => None,
                        })
                        .unwrap_or(ExpressionType::Unresolved);
                }
                self.infer_call_hint(name)
            }
            ExpressionKind::IndexAccess { array, .. } => match self.type_hints[*array] {
                ExpressionType::Array { element, .. } | ExpressionType::List(element) => {
                    element.to_expression_type()
                }
                _ => ExpressionType::Unresolved,
            },
            ExpressionKind::FieldAccess { object, field } => {
                if let ExpressionKind::Name(enum_name) = &self.program.expressions[*object].kind
                    && let Some(enum_id) = self.structs.find_enum(enum_name)
                {
                    return ExpressionType::Enum(enum_id);
                }
                match self.type_hints[*object] {
                    ExpressionType::Struct(identifier) => self
                        .structs
                        .find_field_type(identifier, field)
                        .unwrap_or(ExpressionType::Unresolved),
                    _ => ExpressionType::Unresolved,
                }
            }
            _ => ExpressionType::Unresolved,
        }
    }

    // ====== infer_call_hint ====== //
    fn infer_call_hint(&self, name: &str) -> ExpressionType {
        if let Some(operation) =
            crate::semantic_analysis::buffer_operations::find_buffer_operation(name)
        {
            return operation.result;
        }
        if let Some(destination) = ExpressionType::classify_text_parser(name) {
            return destination;
        }
        if let Some(destination) = ExpressionType::classify_integer_conversion(name) {
            return destination;
        }
        if let Some(destination) = ExpressionType::classify_float_conversion(name) {
            return destination;
        }
        if name == "getline" {
            return ExpressionType::String;
        }
        self.resolve_function(name)
            .map_or(ExpressionType::Unresolved, |function| {
                self.declared_type(&function.return_type)
            })
    }

    // ====== infer_binary_hint ====== //
    fn infer_binary_hint(
        &self,
        operator: &str,
        left: ExpressionId,
        right: ExpressionId,
    ) -> ExpressionType {
        if matches!(
            operator,
            "==" | "!=" | "<" | ">" | "<=" | ">=" | "&&" | "||"
        ) {
            return ExpressionType::Boolean;
        }
        self.choose_numeric_hint(left, right)
    }

    // ====== choose_numeric_hint ====== //
    fn choose_numeric_hint(&self, left: ExpressionId, right: ExpressionId) -> ExpressionType {
        if self.type_hints[left].is_numeric() {
            return self.type_hints[left];
        }
        if self.type_hints[right].is_numeric() {
            return self.type_hints[right];
        }
        ExpressionType::Unresolved
    }

    // ====== select_operand_type ====== //
    pub fn select_operand_type(
        &self,
        identifier: ExpressionId,
        expected: ExpressionType,
    ) -> ExpressionType {
        let ExpressionKind::Binary {
            operator,
            left,
            right,
        } = &self.program.expressions[identifier].kind
        else {
            return expected;
        };
        if matches!(operator.as_str(), "&&" | "||") {
            return ExpressionType::Boolean;
        }
        let is_comparison = matches!(operator.as_str(), "==" | "!=" | "<" | ">" | "<=" | ">=");
        if !is_comparison && expected.is_numeric() {
            return expected;
        }
        let numeric_hint = self.choose_numeric_hint(*left, *right);
        if numeric_hint.is_numeric() {
            return numeric_hint;
        }
        if self.is_float_literal_expression(*left) || self.is_float_literal_expression(*right) {
            return ExpressionType::Float(FloatKind::F64);
        }
        ExpressionType::Integer(DEFAULT_INTEGER_KIND)
    }

    // ====== is_float_literal_expression ====== //
    fn is_float_literal_expression(&self, identifier: ExpressionId) -> bool {
        match &self.program.expressions[identifier].kind {
            ExpressionKind::Float(_) => true,
            ExpressionKind::Negate(child) => matches!(
                self.program.expressions[*child].kind,
                ExpressionKind::Float(_)
            ),
            _ => false,
        }
    }
}
