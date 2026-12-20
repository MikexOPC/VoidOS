use super::super::{LoweringResult, classification::classify_operator, state::Builder};
use super::literals::{read_integer, read_negative_integer};
use crate::abstract_syntax_tree::ExpressionKind as SourceExpression;
use crate::diagnostics::{Diagnostic, ErrorKind};
use crate::integer_kind::FloatKind;
use crate::intermediate_representation::{Constant, ExpressionKind, PrimitiveType};
use crate::semantic_analysis::ExpressionType;
use crate::standard_library::{decode_char, decode_string};

impl Builder<'_> {
    // ====== lower_expression_kind ====== //
    pub fn lower_expression_kind(&self, identifier: usize) -> LoweringResult<ExpressionKind> {
        let expression = &self.analysis.program.expressions[identifier];
        let kind = match &expression.kind {
            SourceExpression::Integer(text) => {
                ExpressionKind::Constant(Constant::Integer(read_integer(text, expression.span)?))
            }
            SourceExpression::Float(text) => {
                let bits = match self.analysis.expression_types[identifier] {
                    ExpressionType::Float(FloatKind::F32) => text
                        .parse::<f32>()
                        .map(|value| (value as f64).to_bits())
                        .map_err(|_| {
                            super::super::create_error(
                                crate::diagnostics::LoweringError::Unsupported,
                                expression.span,
                            )
                        })?,
                    _ => text.parse::<f64>().map(f64::to_bits).map_err(|_| {
                        super::super::create_error(
                            crate::diagnostics::LoweringError::Unsupported,
                            expression.span,
                        )
                    })?,
                };
                ExpressionKind::Constant(Constant::Float(bits))
            }
            SourceExpression::Char(raw) => ExpressionKind::Constant(Constant::Char(
                decode_char(raw)
                    .map_err(|error| Diagnostic::new(ErrorKind::Output(error), expression.span))?,
            )),
            SourceExpression::Boolean(value) => ExpressionKind::Constant(Constant::Boolean(*value)),
            SourceExpression::RawString(raw) => ExpressionKind::Constant(Constant::String(
                decode_string(raw)
                    .map_err(|error| Diagnostic::new(ErrorKind::Output(error), expression.span))?,
            )),
            SourceExpression::Name(name) => {
                ExpressionKind::Load(self.resolve_binding(name, expression.span)?)
            }
            SourceExpression::MutableAccess(name) => {
                let binding = self.resolve_binding(name, expression.span)?;
                self.lower_mutable_access(binding)
            }
            SourceExpression::SharedAccess(name) => {
                ExpressionKind::SharedBorrow(self.resolve_binding(name, expression.span)?)
            }
            SourceExpression::FieldAccess { object, field } => {
                if let SourceExpression::Name(enum_name) =
                    &self.analysis.program.expressions[*object].kind
                    && let Some(&discriminant) = self
                        .enum_variants
                        .get(&(enum_name.as_str(), field.as_str()))
                {
                    ExpressionKind::Constant(Constant::Integer(discriminant))
                } else {
                    self.lower_field_load(identifier)?
                }
            }
            SourceExpression::SharedFieldAccess { .. }
            | SourceExpression::MutableFieldAccess { .. } => self.lower_field_borrow(identifier)?,
            _ => return self.lower_compound_expression(identifier),
        };
        Ok(kind)
    }

    // ====== lower_compound_expression ====== //
    fn lower_compound_expression(&self, identifier: usize) -> LoweringResult<ExpressionKind> {
        let expression = &self.analysis.program.expressions[identifier];
        match &expression.kind {
            SourceExpression::Negate(child) => self.lower_negation(*child, expression.span),
            SourceExpression::LogicalNot(child) => {
                Ok(ExpressionKind::LogicalNot(self.read_expression_id(*child)?))
            }
            SourceExpression::BitwiseNot(child) => {
                Ok(ExpressionKind::BitwiseNot(self.read_expression_id(*child)?))
            }
            SourceExpression::Binary {
                operator,
                left,
                right,
            } => Ok(ExpressionKind::Binary {
                operator: classify_operator(operator, expression.span)?,
                left: self.read_expression_id(*left)?,
                right: self.read_expression_id(*right)?,
            }),
            SourceExpression::Call { name, arguments }
                if self.struct_ids.contains_key(name.as_str()) =>
            {
                self.lower_construction(self.struct_ids[name.as_str()], arguments)
            }
            SourceExpression::Call { name, arguments } => Ok(ExpressionKind::Call {
                target: self.resolve_call_target(name, arguments, expression.span)?,
                arguments: arguments
                    .iter()
                    .map(|&child| self.read_expression_id(child))
                    .collect::<LoweringResult<_>>()?,
            }),
            SourceExpression::ArrayLiteral(elements) => Ok(ExpressionKind::ConstructArray(
                elements
                    .iter()
                    .map(|&child| self.read_expression_id(child))
                    .collect::<LoweringResult<_>>()?,
            )),
            SourceExpression::ArrayRepeat { value, count } => {
                let count = count.parse::<usize>().map_err(|_| {
                    super::super::create_error(
                        crate::diagnostics::LoweringError::Unsupported,
                        expression.span,
                    )
                })?;
                Ok(ExpressionKind::RepeatArray {
                    value: self.read_expression_id(*value)?,
                    count,
                })
            }
            SourceExpression::IndexAccess { array, index } => {
                let lowered_array = self.read_expression_id(*array)?;
                let lowered_index = self.read_expression_id(*index)?;
                Ok(ExpressionKind::LoadIndex {
                    array: lowered_array,
                    index: lowered_index,
                })
            }
            _ => Err(super::super::create_error(
                crate::diagnostics::LoweringError::Unsupported,
                expression.span,
            )),
        }
    }

    // ====== lower_negation ====== //
    fn lower_negation(
        &self,
        child: usize,
        span: crate::diagnostics::Span,
    ) -> LoweringResult<ExpressionKind> {
        if let SourceExpression::Integer(text) = &self.analysis.program.expressions[child].kind {
            return Ok(ExpressionKind::Constant(Constant::Integer(
                read_negative_integer(text, span)?,
            )));
        }
        Ok(ExpressionKind::CheckedNegate(
            self.read_expression_id(child)?,
        ))
    }
}

impl Builder<'_> {
    // ====== lower_mutable_access ====== //
    fn lower_mutable_access(&self, binding: usize) -> ExpressionKind {
        if matches!(
            self.output.bindings[binding].value_type,
            PrimitiveType::Buffer
                | PrimitiveType::List(_)
                | PrimitiveType::Struct(_)
                | PrimitiveType::Array { .. }
        ) {
            return ExpressionKind::ExclusiveBorrow(binding);
        }
        ExpressionKind::InputDestination(binding)
    }
}
