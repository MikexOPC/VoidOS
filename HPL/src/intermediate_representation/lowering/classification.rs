use super::{LoweringResult, create_error};
use crate::abstract_syntax_tree::ParameterAccess;
use crate::diagnostics::{LoweringError, Span};
use crate::integer_kind::IntegerKind;
use crate::intermediate_representation::{
    AccessMode, ArrayElementType, BinaryOperator, PrimitiveType,
};
use crate::semantic_analysis::{
    AnalysisReport, ArrayElementType as SemanticArrayElement, ExpressionType,
};
use std::collections::BTreeMap;

pub(super) type StructIndex<'analysis> = BTreeMap<&'analysis str, usize>;

// ====== classify_type ====== //
pub(super) fn classify_type(kind: ExpressionType, span: Span) -> LoweringResult<PrimitiveType> {
    match kind {
        ExpressionType::Boolean => Ok(PrimitiveType::Boolean),
        ExpressionType::Integer(kind) => Ok(PrimitiveType::Integer(kind)),
        ExpressionType::Float(kind) => Ok(PrimitiveType::Float(kind)),
        ExpressionType::Char => Ok(PrimitiveType::Char),
        ExpressionType::String => Ok(PrimitiveType::String),
        ExpressionType::Buffer => Ok(PrimitiveType::Buffer),
        ExpressionType::List(element) => Ok(PrimitiveType::List(classify_array_element(element))),
        ExpressionType::Struct(identifier) => Ok(PrimitiveType::Struct(identifier.0)),
        ExpressionType::Enum(_) => Ok(PrimitiveType::Integer(IntegerKind::I32)),
        ExpressionType::Array { element, length } => Ok(PrimitiveType::Array {
            element: classify_array_element(element),
            length,
        }),
        ExpressionType::Void => Ok(PrimitiveType::Void),
        _ => Err(create_error(LoweringError::Unsupported, span)),
    }
}

// ====== classify_array_element ====== //
fn classify_array_element(element: SemanticArrayElement) -> ArrayElementType {
    match element {
        SemanticArrayElement::Boolean => ArrayElementType::Boolean,
        SemanticArrayElement::Integer(kind) => ArrayElementType::Integer(kind),
        SemanticArrayElement::Float(kind) => ArrayElementType::Float(kind),
        SemanticArrayElement::Char => ArrayElementType::Char,
        SemanticArrayElement::String => ArrayElementType::String,
        SemanticArrayElement::Struct(identifier) => ArrayElementType::Struct(identifier.0),
        SemanticArrayElement::Enum(_) => ArrayElementType::Integer(IntegerKind::I32),
    }
}

// ====== classify_declared_type ====== //
pub(super) fn classify_declared_type(
    name: &str,
    structs: &StructIndex<'_>,
    enums: &std::collections::BTreeSet<&str>,
    span: Span,
) -> LoweringResult<PrimitiveType> {
    if let Some(inner) = ExpressionType::split_list_type(name) {
        let element_type = classify_declared_type(inner, structs, enums, span)?;
        let element = ArrayElementType::from_primitive_type(element_type)
            .ok_or_else(|| create_error(LoweringError::Unsupported, span))?;
        return Ok(PrimitiveType::List(element));
    }
    if let Some((base, length_text)) = ExpressionType::split_array_type(name) {
        let length = length_text
            .parse::<usize>()
            .map_err(|_| create_error(LoweringError::Unsupported, span))?;
        let element_type = classify_declared_type(base, structs, enums, span)?;
        let element = ArrayElementType::from_primitive_type(element_type)
            .ok_or_else(|| create_error(LoweringError::Unsupported, span))?;
        return Ok(PrimitiveType::Array { element, length });
    }
    if let Some(&identifier) = structs.get(name) {
        return Ok(PrimitiveType::Struct(identifier));
    }
    if enums.contains(name) {
        return Ok(PrimitiveType::Integer(IntegerKind::I32));
    }
    classify_type(ExpressionType::classify_declared_type(name), span)
}

// ====== index_enums ====== //
pub(super) fn index_enums(analysis: &AnalysisReport) -> std::collections::BTreeSet<&str> {
    analysis
        .program
        .enums
        .iter()
        .map(|declaration| declaration.name.as_str())
        .collect()
}

// ====== index_structs ====== //
pub(super) fn index_structs(analysis: &AnalysisReport) -> StructIndex<'_> {
    analysis
        .program
        .structs
        .iter()
        .enumerate()
        .map(|(index, declaration)| (declaration.name.as_str(), index))
        .collect()
}

// ====== classify_operator ====== //
pub(super) fn classify_operator(text: &str, span: Span) -> LoweringResult<BinaryOperator> {
    let operator = match text {
        "+" => BinaryOperator::CheckedAdd,
        "-" => BinaryOperator::CheckedSubtract,
        "*" => BinaryOperator::CheckedMultiply,
        "/" => BinaryOperator::CheckedDivide,
        "%" => BinaryOperator::CheckedRemainder,
        "&" => BinaryOperator::BitwiseAnd,
        "^" => BinaryOperator::BitwiseXor,
        "|" => BinaryOperator::BitwiseOr,
        "<<" => BinaryOperator::CheckedShiftLeft,
        ">>" => BinaryOperator::CheckedShiftRight,
        "==" => BinaryOperator::Equal,
        "!=" => BinaryOperator::NotEqual,
        "<" => BinaryOperator::Less,
        "<=" => BinaryOperator::LessOrEqual,
        ">" => BinaryOperator::Greater,
        ">=" => BinaryOperator::GreaterOrEqual,
        "&&" => BinaryOperator::ShortCircuitAnd,
        "||" => BinaryOperator::ShortCircuitOr,
        _ => return Err(create_error(LoweringError::Unsupported, span)),
    };
    Ok(operator)
}

// ====== classify_access ====== //
pub(super) fn classify_access(access: ParameterAccess) -> AccessMode {
    match access {
        ParameterAccess::Value => AccessMode::Owned,
        ParameterAccess::Shared => AccessMode::Shared,
        ParameterAccess::Exclusive => AccessMode::Exclusive,
    }
}
