use super::super::super::{Resolver, expression_type::ExpressionType};
use crate::abstract_syntax_tree::{ExpressionId, ExpressionKind, ParameterAccess};
use crate::diagnostics::{SemanticError, Span};
use crate::semantic_analysis::StructId;

impl Resolver<'_, '_> {
    // ====== classify_field_access ====== //
    pub fn classify_field_access(&mut self, identifier: ExpressionId) -> ExpressionType {
        let program = self.program;
        if let ExpressionKind::FieldAccess { object, field } = &program.expressions[identifier].kind
            && let ExpressionKind::Name(enum_name) = &program.expressions[*object].kind
            && let Some(enum_id) = self.structs.find_enum(enum_name)
        {
            self.expression_types[*object] = ExpressionType::Enum(enum_id);
            if self.structs.find_enum_variant(enum_id, field).is_some() {
                return ExpressionType::Enum(enum_id);
            }
            self.report_error(
                SemanticError::UnknownField,
                program.expressions[identifier].span,
            );
            return ExpressionType::Unresolved;
        }
        let mut nodes = Vec::new();
        let mut current = identifier;
        let mut field_type = loop {
            match &program.expressions[current].kind {
                ExpressionKind::FieldAccess { object, .. } => {
                    nodes.push(current);
                    current = *object;
                }
                ExpressionKind::Name(name) => {
                    let root_span = program.expressions[current].span;
                    self.check_reference(name, root_span);
                    let root_type = self.read_binding_type(name);
                    self.expression_types[current] = root_type;
                    break root_type;
                }
                _ => break self.expression_types[current],
            }
        };
        for &node in nodes.iter().rev() {
            let ExpressionKind::FieldAccess { field, .. } = &program.expressions[node].kind else {
                continue;
            };
            field_type = self.read_field_type(field_type, field, program.expressions[node].span);
            self.expression_types[node] = field_type;
        }
        self.reject_move_out_of_field(field_type, program.expressions[identifier].span)
    }

    // ====== classify_field_expression ====== //
    pub fn classify_field_expression(&mut self, identifier: ExpressionId) -> ExpressionType {
        let program = self.program;
        let expression = &program.expressions[identifier];
        match &expression.kind {
            ExpressionKind::MutableFieldAccess { name, fields } => {
                self.classify_mutable_field_access(name, fields, expression.span)
            }
            ExpressionKind::SharedFieldAccess { name, fields } => {
                self.classify_shared_field_access(name, fields, expression.span)
            }
            _ => self.classify_field_access(identifier),
        }
    }

    // ====== reject_move_out_of_field ====== //
    fn reject_move_out_of_field(
        &mut self,
        field_type: ExpressionType,
        span: Span,
    ) -> ExpressionType {
        if self.structs.is_copyable_type(field_type) {
            return field_type;
        }
        self.report_error(SemanticError::MoveOutOfField, span);
        ExpressionType::Unresolved
    }

    // ====== classify_shared_field_access ====== //
    pub fn classify_shared_field_access(
        &mut self,
        name: &str,
        fields: &[String],
        span: Span,
    ) -> ExpressionType {
        self.check_reference(name, span);
        self.read_field_path_type(name, fields, span)
    }

    // ====== classify_mutable_field_access ====== //
    pub fn classify_mutable_field_access(
        &mut self,
        name: &str,
        fields: &[String],
        span: Span,
    ) -> ExpressionType {
        self.check_modification(name, span);
        self.read_field_path_type(name, fields, span)
    }

    // ====== check_field_assignment ====== //
    pub fn check_field_assignment(
        &mut self,
        name: &str,
        fields: &[String],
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
        let expected = self.read_field_path_type(name, fields, span);
        self.check_typed_expression(value, expected);
    }

    // ====== read_field_path_type ====== //
    fn read_field_path_type(
        &mut self,
        name: &str,
        fields: &[String],
        span: Span,
    ) -> ExpressionType {
        let mut field_type = self.read_binding_type(name);
        for field in fields {
            field_type = self.read_field_type(field_type, field, span);
        }
        field_type
    }

    // ====== read_binding_type ====== //
    fn read_binding_type(&self, name: &str) -> ExpressionType {
        self.bindings
            .resolve_binding(name)
            .map_or(ExpressionType::Unresolved, |binding| {
                binding.expression_type
            })
    }

    // ====== read_field_type_checked ====== //
    pub(super) fn read_field_type_checked(
        &mut self,
        owner: ExpressionType,
        field: &str,
        span: Span,
    ) -> ExpressionType {
        self.read_field_type(owner, field, span)
    }

    // ====== read_field_type ====== //
    fn read_field_type(
        &mut self,
        owner: ExpressionType,
        field: &str,
        span: Span,
    ) -> ExpressionType {
        match owner {
            ExpressionType::Unresolved | ExpressionType::NonBoolean => ExpressionType::Unresolved,
            ExpressionType::Struct(identifier) => self.read_struct_field(identifier, field, span),
            _ => {
                self.report_error(SemanticError::UnknownField, span);
                ExpressionType::Unresolved
            }
        }
    }

    // ====== read_struct_field ====== //
    fn read_struct_field(
        &mut self,
        identifier: StructId,
        field: &str,
        span: Span,
    ) -> ExpressionType {
        if let Some(field_type) = self.structs.find_field_type(identifier, field) {
            return field_type;
        }
        self.report_error(SemanticError::UnknownField, span);
        ExpressionType::Unresolved
    }

    // ====== classify_constructor_call ====== //
    pub fn classify_constructor_call(
        &mut self,
        identifier: StructId,
        arguments: &[ExpressionId],
    ) -> ExpressionType {
        let structs = self.structs;
        let fields = &structs.read_entry(identifier).fields;
        if fields.len() == arguments.len() {
            for (&argument, field) in arguments.iter().zip(fields) {
                self.check_type_compatibility(
                    self.expression_types[argument],
                    field.field_type,
                    self.program.expressions[argument].span,
                );
            }
        }
        ExpressionType::Struct(identifier)
    }
}
