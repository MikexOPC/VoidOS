use super::function_calls::is_deferred_call;
use super::struct_cycles::break_cycles_and_derive_copy;
use crate::abstract_syntax_tree::{Program, StructDeclaration};
use crate::diagnostics::{Diagnostic, ErrorKind, SemanticError, Span};
use crate::semantic_analysis::{
    ArrayElementType, EnumId, ExpressionType, MAXIMUM_ARRAY_LENGTH, StructId,
};
use std::collections::{BTreeMap, BTreeSet};

pub(crate) struct StructField<'program> {
    pub name: &'program str,
    pub field_type: ExpressionType,
    pub span: Span,
}

pub(crate) struct StructInfo<'program> {
    pub fields: Vec<StructField<'program>>,
    pub is_copyable: bool,
    pub nesting_depth: usize,
}

pub(crate) struct EnumInfo<'program> {
    pub variants: Vec<&'program str>,
}

#[derive(Default)]
pub(crate) struct StructTable<'program> {
    pub entries: Vec<StructInfo<'program>>,
    indexes: BTreeMap<&'program str, StructId>,
    pub enums: Vec<EnumInfo<'program>>,
    enum_indexes: BTreeMap<&'program str, EnumId>,
}

impl<'program> StructTable<'program> {
    // ====== find ====== //
    pub fn find(&self, name: &str) -> Option<StructId> {
        self.indexes.get(name).copied()
    }

    // ====== find_enum ====== //
    pub fn find_enum(&self, name: &str) -> Option<EnumId> {
        self.enum_indexes.get(name).copied()
    }

    // ====== read_enum_entry ====== //
    pub fn read_enum_entry(&self, identifier: EnumId) -> &EnumInfo<'program> {
        &self.enums[identifier.0]
    }

    // ====== find_enum_variant ====== //
    pub fn find_enum_variant(&self, identifier: EnumId, variant: &str) -> Option<usize> {
        self.read_enum_entry(identifier)
            .variants
            .iter()
            .position(|&candidate| candidate == variant)
    }

    // ====== read_entry ====== //
    pub fn read_entry(&self, identifier: StructId) -> &StructInfo<'program> {
        &self.entries[identifier.0]
    }

    // ====== find_field_type ====== //
    pub fn find_field_type(&self, identifier: StructId, field: &str) -> Option<ExpressionType> {
        self.read_entry(identifier)
            .fields
            .iter()
            .find(|candidate| candidate.name == field)
            .map(|candidate| candidate.field_type)
    }

    // ====== resolve_type ====== //
    pub fn resolve_type(&self, name: &str) -> ExpressionType {
        if let Some((base, length_text)) = ExpressionType::split_array_type(name) {
            return self.resolve_array_type(base, length_text);
        }
        if let Some(inner) = ExpressionType::split_list_type(name) {
            return self.resolve_list_type(inner);
        }
        let primitive = ExpressionType::classify_declared_type(name);
        if primitive != ExpressionType::Unresolved {
            return primitive;
        }
        if let Some(identifier) = self.find(name) {
            return ExpressionType::Struct(identifier);
        }
        self.find_enum(name)
            .map_or(ExpressionType::Unresolved, ExpressionType::Enum)
    }

    // ====== resolve_list_type ====== //
    fn resolve_list_type(&self, inner: &str) -> ExpressionType {
        let element_type = self.resolve_type(inner);
        let Some(element) = ArrayElementType::from_expression_type(element_type) else {
            return ExpressionType::Unresolved;
        };
        if !self.is_copyable_type(element_type) {
            return ExpressionType::Unresolved;
        }
        ExpressionType::List(element)
    }

    // ====== resolve_array_type ====== //
    fn resolve_array_type(&self, base: &str, length_text: &str) -> ExpressionType {
        let Ok(length) = length_text.parse::<usize>() else {
            return ExpressionType::Unresolved;
        };
        if length == 0 || length > MAXIMUM_ARRAY_LENGTH || base.contains('[') {
            return ExpressionType::Unresolved;
        }
        let element_type = self.resolve_type(base);
        let Some(element) = ArrayElementType::from_expression_type(element_type) else {
            return ExpressionType::Unresolved;
        };
        if !self.is_copyable_type(element_type) {
            return ExpressionType::Unresolved;
        }
        ExpressionType::Array { element, length }
    }

    // ====== validate_declared_type ====== //
    pub fn validate_declared_type(&self, name: &str) -> Option<SemanticError> {
        if let Some(inner) = ExpressionType::split_list_type(name) {
            let element_type = self.resolve_type(inner);
            if element_type == ExpressionType::Unresolved {
                return Some(SemanticError::UnknownType);
            }
            if ArrayElementType::from_expression_type(element_type).is_none()
                || !self.is_copyable_type(element_type)
            {
                return Some(SemanticError::UnsupportedArrayElement);
            }
            return None;
        }
        let Some((base, length_text)) = ExpressionType::split_array_type(name) else {
            return (self.resolve_type(name) == ExpressionType::Unresolved)
                .then_some(SemanticError::UnknownType);
        };
        let length = length_text.parse::<usize>().ok();
        if length.is_none_or(|value| value == 0 || value > MAXIMUM_ARRAY_LENGTH) {
            return Some(SemanticError::ArrayLengthOutOfRange);
        }
        if base.contains('[') {
            return Some(SemanticError::UnsupportedArrayElement);
        }
        let element_type = self.resolve_type(base);
        if element_type == ExpressionType::Unresolved {
            return Some(SemanticError::UnknownType);
        }
        if ArrayElementType::from_expression_type(element_type).is_none()
            || !self.is_copyable_type(element_type)
        {
            return Some(SemanticError::UnsupportedArrayElement);
        }
        None
    }

    // ====== is_copyable_type ====== //
    pub fn is_copyable_type(&self, value_type: ExpressionType) -> bool {
        match value_type {
            ExpressionType::Buffer | ExpressionType::List(_) => false,
            ExpressionType::Struct(identifier) => self.read_entry(identifier).is_copyable,
            ExpressionType::Array { element, .. } => {
                self.is_copyable_type(element.to_expression_type())
            }
            _ => true,
        }
    }
}

// ====== build_struct_table ====== //
pub(crate) fn build_struct_table<'program>(
    program: &'program Program,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) -> StructTable<'program> {
    let mut table = StructTable::default();
    let registered = register_structs(program, &mut table, diagnostics, maximum_errors);
    register_enums(program, &mut table, diagnostics, maximum_errors);
    for (declaration, identifier) in registered {
        let fields = resolve_fields(declaration, &table, diagnostics, maximum_errors);
        table.entries[identifier.0].fields = fields;
    }
    break_cycles_and_derive_copy(&mut table, diagnostics, maximum_errors);
    validate_struct_array_fields(&mut table, diagnostics, maximum_errors);
    table
}

// ====== validate_struct_array_fields ====== //
fn validate_struct_array_fields(
    table: &mut StructTable<'_>,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) {
    let mut invalid = Vec::new();
    for (struct_index, info) in table.entries.iter().enumerate() {
        for (field_index, field) in info.fields.iter().enumerate() {
            let ExpressionType::Array {
                element: ArrayElementType::Struct(inner),
                ..
            } = field.field_type
            else {
                continue;
            };
            if !table.entries[inner.0].is_copyable {
                invalid.push((struct_index, field_index, field.span));
            }
        }
    }
    for (struct_index, field_index, span) in invalid {
        push_error(
            diagnostics,
            maximum_errors,
            SemanticError::UnsupportedArrayElement,
            span,
        );
        table.entries[struct_index].fields[field_index].field_type = ExpressionType::Unresolved;
    }
}

// ====== register_structs ====== //
fn register_structs<'program>(
    program: &'program Program,
    table: &mut StructTable<'program>,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) -> Vec<(&'program StructDeclaration, StructId)> {
    let function_names = collect_function_names(program);
    let mut registered = Vec::new();
    for declaration in &program.structs {
        let name = declaration.name.as_str();
        if is_reserved_struct_name(name, &function_names) || table.indexes.contains_key(name) {
            push_error(
                diagnostics,
                maximum_errors,
                SemanticError::StructNameOrFieldDuplicate,
                declaration.span,
            );
            continue;
        }
        let identifier = StructId(table.entries.len());
        table.entries.push(StructInfo {
            fields: Vec::new(),
            is_copyable: true,
            nesting_depth: 1,
        });
        table.indexes.insert(name, identifier);
        registered.push((declaration, identifier));
    }
    registered
}

// ====== register_enums ====== //
fn register_enums<'program>(
    program: &'program Program,
    table: &mut StructTable<'program>,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) {
    let function_names = collect_function_names(program);
    for declaration in &program.enums {
        let name = declaration.name.as_str();
        if is_reserved_struct_name(name, &function_names)
            || table.indexes.contains_key(name)
            || table.enum_indexes.contains_key(name)
        {
            push_error(
                diagnostics,
                maximum_errors,
                SemanticError::StructNameOrFieldDuplicate,
                declaration.span,
            );
            continue;
        }
        let mut variants = Vec::new();
        for variant in &declaration.variants {
            if variants.contains(&variant.name.as_str()) {
                push_error(
                    diagnostics,
                    maximum_errors,
                    SemanticError::StructNameOrFieldDuplicate,
                    variant.span,
                );
                continue;
            }
            variants.push(variant.name.as_str());
        }
        let identifier = EnumId(table.enums.len());
        table.enums.push(EnumInfo { variants });
        table.enum_indexes.insert(name, identifier);
    }
}

// ====== collect_function_names ====== //
fn collect_function_names(program: &Program) -> BTreeSet<&str> {
    program
        .functions
        .iter()
        .map(|function| function.name.as_str())
        .collect()
}

// ====== is_reserved_struct_name ====== //
fn is_reserved_struct_name(name: &str, function_names: &BTreeSet<&str>) -> bool {
    ExpressionType::classify_declared_type(name) != ExpressionType::Unresolved
        || ExpressionType::classify_text_parser(name).is_some()
        || is_deferred_call(name)
        || function_names.contains(name)
}

// ====== resolve_fields ====== //
fn resolve_fields<'program>(
    declaration: &'program StructDeclaration,
    table: &StructTable<'program>,
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) -> Vec<StructField<'program>> {
    let mut fields: Vec<StructField<'program>> = Vec::new();
    for field in &declaration.fields {
        if fields.iter().any(|existing| existing.name == field.name) {
            let error = SemanticError::StructNameOrFieldDuplicate;
            push_error(diagnostics, maximum_errors, error, field.span);
            continue;
        }
        let field_type = table.resolve_type(&field.declared_type);
        if let Some(error) = table.validate_declared_type(&field.declared_type) {
            push_error(diagnostics, maximum_errors, error, field.span);
        }
        fields.push(StructField {
            name: field.name.as_str(),
            field_type,
            span: field.span,
        });
    }
    fields
}

// ====== push_error ====== //
pub(super) fn push_error(
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
    error: SemanticError,
    span: Span,
) {
    if diagnostics.len() < maximum_errors {
        diagnostics.push(Diagnostic::new(ErrorKind::Semantic(error), span));
    }
}
