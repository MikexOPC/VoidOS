mod bindings;
mod expression_type;
mod expressions;
mod traversal;
mod typing;
use super::declarations::{FunctionSignatures, StructTable};
use crate::abstract_syntax_tree::{
    ExpressionId, ExpressionKind, Function, Parameter, ParameterAccess, Program, StatementId,
    StatementKind,
};
use crate::diagnostics::{Diagnostic, ErrorKind, SemanticError, Span};
use bindings::{Binding, Bindings};
pub use expression_type::{
    ArrayElementType, EnumId, ExpressionType, MAXIMUM_ARRAY_LENGTH, StructId,
};
use std::collections::BTreeSet;

struct Resolver<'program, 'errors> {
    pub program: &'program Program,
    pub bindings: Bindings<'program>,
    pub diagnostics: &'errors mut Vec<Diagnostic>,
    pub maximum_errors: usize,
    pub expression_types: Vec<ExpressionType>,
    pub type_hints: Vec<ExpressionType>,
    pub signatures: &'errors FunctionSignatures<'program>,
    pub structs: &'errors StructTable<'program>,
    pub return_type: ExpressionType,
    pub direct_call_arguments: BTreeSet<ExpressionId>,
}

// ====== check_names_and_conditions ====== //
pub(super) fn check_names_and_conditions(
    program: &Program,
    (signatures, structs): (&FunctionSignatures<'_>, &StructTable<'_>),
    diagnostics: &mut Vec<Diagnostic>,
    maximum_errors: usize,
) -> Vec<ExpressionType> {
    let mut resolver = Resolver {
        program,
        bindings: Bindings::default(),
        diagnostics,
        maximum_errors,
        expression_types: vec![ExpressionType::Unresolved; program.expressions.len()],
        type_hints: vec![ExpressionType::Unresolved; program.expressions.len()],
        signatures,
        structs,
        return_type: ExpressionType::Unresolved,
        direct_call_arguments: collect_direct_call_arguments(program),
    };
    resolver.bindings.enter_scope();
    for &identifier in &program.global_variables {
        resolver.check_global_ownership(identifier);
        resolver.visit_statement(identifier);
    }
    for function in &program.functions {
        if resolver.diagnostics.len() >= maximum_errors {
            break;
        }
        resolver.visit_function(function);
    }
    resolver.expression_types
}

// ====== collect_direct_call_arguments ====== //
fn collect_direct_call_arguments(program: &Program) -> BTreeSet<ExpressionId> {
    let mut direct_arguments = BTreeSet::new();
    for expression in &program.expressions {
        let ExpressionKind::Call { arguments, .. } = &expression.kind else {
            continue;
        };
        for &argument in arguments {
            if matches!(program.expressions[argument].kind, ExpressionKind::Name(_)) {
                direct_arguments.insert(argument);
            }
        }
    }
    direct_arguments
}

impl<'program> Resolver<'program, '_> {
    // ====== declared_type ====== //
    pub fn declared_type(&self, name: &str) -> ExpressionType {
        self.structs.resolve_type(name)
    }

    // ====== check_known_type ====== //
    pub fn check_known_type(&mut self, name: &str, span: Span) {
        if let Some(error) = self.structs.validate_declared_type(name) {
            self.report_error(error, span);
        }
    }

    // ====== visit_function ====== //
    fn visit_function(&mut self, function: &'program Function) {
        self.check_known_type(&function.return_type, function.span);
        self.return_type = self.declared_type(&function.return_type);
        self.bindings.enter_scope();
        for parameter in &function.parameters {
            self.check_parameter_access(parameter);
            let binding = Binding {
                is_constant: false,
                expression_type: self.declared_type(&parameter.declared_type),
                access: parameter.access,
            };
            self.declare_name(&parameter.name, binding, parameter.span);
        }
        self.visit_function_body(function.body);
        self.bindings.leave_scope();
    }

    // ====== check_parameter_access ====== //
    fn check_parameter_access(&mut self, parameter: &Parameter) {
        self.check_known_type(&parameter.declared_type, parameter.span);
        if parameter.access == ParameterAccess::Value {
            return;
        }
        let declared = self.declared_type(&parameter.declared_type);
        if !matches!(
            declared,
            ExpressionType::Buffer
                | ExpressionType::List(_)
                | ExpressionType::Struct(_)
                | ExpressionType::Array { .. }
                | ExpressionType::Unresolved
        ) {
            self.report_error(SemanticError::ReferenceToUnownedType, parameter.span);
        }
    }

    // ====== check_global_ownership ====== //
    fn check_global_ownership(&mut self, identifier: StatementId) {
        let statement = &self.program.statements[identifier];
        let StatementKind::Variable(declaration) = &statement.kind else {
            return;
        };
        let declared = self.declared_type(&declaration.declared_type);
        if matches!(declared, ExpressionType::Buffer | ExpressionType::List(_)) {
            self.report_error(SemanticError::GlobalBuffer, statement.span);
        } else if !self.structs.is_copyable_type(declared) {
            self.report_error(SemanticError::GlobalOwnedStruct, statement.span);
        }
    }

    // ====== report_error ====== //
    pub fn report_error(&mut self, error: SemanticError, span: Span) {
        if self.diagnostics.len() < self.maximum_errors {
            self.diagnostics
                .push(Diagnostic::new(ErrorKind::Semantic(error), span));
        }
    }

    // ====== declare_name ====== //
    pub fn declare_name(&mut self, name: &'program str, binding: Binding, span: Span) {
        if !self.bindings.declare_binding(name, binding) {
            self.report_error(SemanticError::DuplicateVariable, span);
        }
    }

    // ====== check_reference ====== //
    pub fn check_reference(&mut self, name: &str, span: Span) {
        if self.bindings.resolve_binding(name).is_none() {
            self.report_error(SemanticError::UnknownVariable, span);
        }
    }

    // ====== check_modification ====== //
    pub fn check_modification(&mut self, name: &str, span: Span) {
        match self.bindings.resolve_binding(name) {
            None => self.report_error(SemanticError::UnknownVariable, span),
            Some(binding) if binding.is_constant => {
                self.report_error(SemanticError::ModifyConstant, span)
            }
            Some(_) => {}
        }
    }
}
