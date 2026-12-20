use super::super::{LoweringResult, create_error, state::Builder};
use crate::abstract_syntax_tree::ExpressionKind as SourceExpression;
use crate::diagnostics::{LoweringError, Span};
use crate::intermediate_representation::{BindingId, ExpressionKind, PrimitiveType};

impl Builder<'_> {
    // ====== lower_field_load ====== //
    pub fn lower_field_load(&self, identifier: usize) -> LoweringResult<ExpressionKind> {
        let program = &self.analysis.program;
        if let SourceExpression::FieldAccess { object, field } =
            &program.expressions[identifier].kind
            && !super::is_binding_field_chain(&program.expressions, *object)
        {
            let lowered_object = self.read_expression_id(*object)?;
            let object_type = self.output.expressions[lowered_object].value_type;
            let span = program.expressions[identifier].span;
            let field_index = self.find_struct_field_index(object_type, field, span)?;
            return Ok(ExpressionKind::LoadFieldOf {
                object: lowered_object,
                field: field_index,
            });
        }
        let mut names: Vec<&str> = Vec::new();
        let mut current = identifier;
        let root = loop {
            let expression = &program.expressions[current];
            match &expression.kind {
                SourceExpression::FieldAccess { object, field } => {
                    names.push(field);
                    current = *object;
                }
                SourceExpression::Name(name) => break (name.as_str(), expression.span),
                _ => return Err(create_error(LoweringError::Unsupported, expression.span)),
            }
        };
        names.reverse();
        let binding = self.resolve_binding(root.0, root.1)?;
        let span = program.expressions[identifier].span;
        let path = self.resolve_field_path(binding, names.into_iter(), span)?;
        Ok(ExpressionKind::LoadField { binding, path })
    }

    // ====== lower_field_shared_borrow ====== //
    pub fn lower_field_shared_borrow(&self, identifier: usize) -> LoweringResult<ExpressionKind> {
        let ExpressionKind::LoadField { binding, path } = self.lower_field_load(identifier)? else {
            let span = self.analysis.program.expressions[identifier].span;
            return Err(create_error(LoweringError::Unsupported, span));
        };
        Ok(ExpressionKind::SharedFieldBorrow { binding, path })
    }

    // ====== find_struct_field_index ====== //
    pub fn find_struct_field_index(
        &self,
        owner: PrimitiveType,
        name: &str,
        span: Span,
    ) -> LoweringResult<usize> {
        let PrimitiveType::Struct(struct_id) = owner else {
            return Err(create_error(LoweringError::Unsupported, span));
        };
        self.output.structs[struct_id]
            .fields
            .iter()
            .position(|field| field.name == name)
            .ok_or_else(|| create_error(LoweringError::Unsupported, span))
    }

    // ====== lower_field_borrow ====== //
    pub fn lower_field_borrow(&self, identifier: usize) -> LoweringResult<ExpressionKind> {
        let expression = &self.analysis.program.expressions[identifier];
        let (name, fields, is_exclusive) = match &expression.kind {
            SourceExpression::SharedFieldAccess { name, fields } => (name, fields, false),
            SourceExpression::MutableFieldAccess { name, fields } => (name, fields, true),
            _ => return Err(create_error(LoweringError::Unsupported, expression.span)),
        };
        let binding = self.resolve_binding(name, expression.span)?;
        let path =
            self.resolve_field_path(binding, fields.iter().map(String::as_str), expression.span)?;
        if is_exclusive {
            return Ok(ExpressionKind::ExclusiveFieldBorrow { binding, path });
        }
        Ok(ExpressionKind::SharedFieldBorrow { binding, path })
    }

    // ====== lower_construction ====== //
    pub fn lower_construction(
        &self,
        struct_id: usize,
        arguments: &[usize],
    ) -> LoweringResult<ExpressionKind> {
        let fields = arguments
            .iter()
            .map(|&argument| self.read_expression_id(argument))
            .collect::<LoweringResult<_>>()?;
        Ok(ExpressionKind::Construct { struct_id, fields })
    }

    // ====== resolve_field_path ====== //
    pub fn resolve_field_path<'name>(
        &self,
        binding: BindingId,
        names: impl Iterator<Item = &'name str>,
        span: Span,
    ) -> LoweringResult<Vec<usize>> {
        let mut current = self.output.bindings[binding].value_type;
        let mut path = Vec::new();
        for name in names {
            let PrimitiveType::Struct(struct_id) = current else {
                return Err(create_error(LoweringError::Unsupported, span));
            };
            let fields = &self.output.structs[struct_id].fields;
            let index = fields
                .iter()
                .position(|field| field.name == name)
                .ok_or_else(|| create_error(LoweringError::Unsupported, span))?;
            path.push(index);
            current = fields[index].value_type;
        }
        Ok(path)
    }
}
