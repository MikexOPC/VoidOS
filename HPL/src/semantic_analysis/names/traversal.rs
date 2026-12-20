use super::Resolver;
use super::expression_type::ExpressionType;
use crate::abstract_syntax_tree::{ExpressionId, StatementId, StatementKind, WhenArm, WhenPattern};
use crate::diagnostics::{SemanticError, Span};
use crate::integer_kind::parse_integer_literal;
use std::collections::BTreeSet;

enum Work {
    Statement(StatementId),
    Condition(ExpressionId),
    LeaveScope,
}

impl Resolver<'_, '_> {
    // ====== visit_function_body ====== //
    pub fn visit_function_body(&mut self, body: StatementId) {
        if let StatementKind::Block(children) = &self.program.statements[body].kind {
            self.run_work(
                children
                    .iter()
                    .rev()
                    .map(|&identifier| Work::Statement(identifier))
                    .collect(),
            );
        }
    }

    // ====== visit_statement ====== //
    pub fn visit_statement(&mut self, identifier: StatementId) {
        self.run_work(vec![Work::Statement(identifier)]);
    }

    // ====== run_work ====== //
    fn run_work(&mut self, mut pending: Vec<Work>) {
        while let Some(work) = pending.pop() {
            if self.diagnostics.len() >= self.maximum_errors {
                break;
            }
            match work {
                Work::Statement(identifier) => self.process_statement(identifier, &mut pending),
                Work::Condition(identifier) => self.check_condition(identifier),
                Work::LeaveScope => self.bindings.leave_scope(),
            }
        }
    }

    // ====== process_statement ====== //
    fn process_statement(&mut self, identifier: StatementId, pending: &mut Vec<Work>) {
        let statement = &self.program.statements[identifier];
        match &statement.kind {
            StatementKind::Variable(binding) => {
                self.check_variable_declaration(binding, statement.span)
            }
            StatementKind::Assign { name, value } => {
                self.check_assignment(name, *value, statement.span);
            }
            StatementKind::Increment(name) => self.check_increment(name, statement.span),
            StatementKind::AssignField {
                name,
                fields,
                value,
            } => self.check_field_assignment(name, fields, *value, statement.span),
            StatementKind::AssignPath { name, steps, value } => {
                self.check_path_assignment(name, steps, *value, statement.span)
            }
            StatementKind::Call(expression) => {
                self.visit_expression(*expression, ExpressionType::Unresolved);
            }
            StatementKind::Return(Some(expression)) => {
                self.check_typed_expression(*expression, self.return_type);
            }
            StatementKind::Block(children) => {
                self.bindings.enter_scope();
                pending.push(Work::LeaveScope);
                pending.extend(children.iter().rev().map(|&child| Work::Statement(child)));
            }
            _ => self.schedule_control_flow(&statement.kind, pending),
        }
    }

    // ====== schedule_control_flow ====== //
    fn schedule_control_flow(&mut self, kind: &StatementKind, pending: &mut Vec<Work>) {
        match kind {
            StatementKind::If {
                condition,
                then_block,
                else_branch,
            } => {
                if let Some(branch) = else_branch {
                    pending.push(Work::Statement(*branch));
                }
                pending.push(Work::Statement(*then_block));
                pending.push(Work::Condition(*condition));
            }
            StatementKind::While { condition, body } => {
                pending.push(Work::Statement(*body));
                pending.push(Work::Condition(*condition));
            }
            StatementKind::For { .. } => self.schedule_for(kind, pending),
            StatementKind::When { target, arms } => {
                self.check_when(*target, arms, pending);
            }
            _ => {}
        }
    }

    // ====== schedule_for ====== //
    fn schedule_for(&mut self, kind: &StatementKind, pending: &mut Vec<Work>) {
        if let StatementKind::For {
            initializer,
            condition,
            update,
            body,
        } = kind
        {
            self.bindings.enter_scope();
            pending.push(Work::LeaveScope);
            pending.push(Work::Statement(*update));
            pending.push(Work::Statement(*body));
            pending.push(Work::Condition(*condition));
            pending.push(Work::Statement(*initializer));
        }
    }

    // ====== check_when ====== //
    fn check_when(&mut self, target: usize, arms: &[WhenArm], pending: &mut Vec<Work>) {
        let target_type = self.visit_expression(target, ExpressionType::Unresolved);
        for arm in arms.iter().rev() {
            pending.push(Work::Statement(arm.body));
        }
        if target_type == ExpressionType::Void {
            self.report_error(
                SemanticError::VoidValue,
                self.program.expressions[target].span,
            );
            return;
        }
        if target_type.is_deferred() {
            return;
        }
        match target_type {
            ExpressionType::Enum(enum_id) => self.check_when_enum(enum_id, arms),
            ExpressionType::Integer(kind) => self.check_when_integer(kind, arms),
            _ => {
                self.report_error(
                    SemanticError::TypeMismatch,
                    self.program.expressions[target].span,
                );
            }
        }
    }

    // ====== check_when_enum ====== //
    fn check_when_enum(&mut self, enum_id: super::expression_type::EnumId, arms: &[WhenArm]) {
        let variant_count = self.structs.read_enum_entry(enum_id).variants.len();
        let mut seen = BTreeSet::new();
        let mut has_wildcard = false;
        for arm in arms {
            match &arm.pattern {
                WhenPattern::Wildcard => {
                    if has_wildcard {
                        self.report_error(SemanticError::StructNameOrFieldDuplicate, arm.span);
                    }
                    has_wildcard = true;
                }
                WhenPattern::Variant { enum_name, variant } => {
                    if self.structs.find_enum(enum_name) != Some(enum_id) {
                        self.report_error(SemanticError::TypeMismatch, arm.span);
                        continue;
                    }
                    let Some(index) = self.structs.find_enum_variant(enum_id, variant) else {
                        self.report_error(SemanticError::UnknownField, arm.span);
                        continue;
                    };
                    if !seen.insert(index) {
                        self.report_error(SemanticError::StructNameOrFieldDuplicate, arm.span);
                    }
                }
                WhenPattern::Integer(_) | WhenPattern::NegativeInteger(_) => {
                    self.report_error(SemanticError::TypeMismatch, arm.span);
                }
            }
        }
        if !has_wildcard && seen.len() < variant_count {
            let span = arms
                .last()
                .map_or(Span::point(Default::default()), |a| a.span);
            self.report_error(SemanticError::MissingReturnPath, span);
        }
    }

    // ====== check_when_integer ====== //
    fn check_when_integer(&mut self, kind: crate::integer_kind::IntegerKind, arms: &[WhenArm]) {
        let mut seen = BTreeSet::new();
        let mut has_wildcard = false;
        for arm in arms {
            match &arm.pattern {
                WhenPattern::Wildcard => {
                    if has_wildcard {
                        self.report_error(SemanticError::StructNameOrFieldDuplicate, arm.span);
                    }
                    has_wildcard = true;
                }
                WhenPattern::Integer(text) => {
                    let Some(val) = parse_integer_literal(text)
                        .and_then(|v| i128::try_from(v).ok())
                        .filter(|&v| kind.contains(v))
                    else {
                        self.report_error(SemanticError::IntegerLiteralRange, arm.span);
                        continue;
                    };
                    if !seen.insert(val) {
                        self.report_error(SemanticError::StructNameOrFieldDuplicate, arm.span);
                    }
                }
                WhenPattern::NegativeInteger(text) => {
                    let Some(val) = parse_integer_literal(text)
                        .and_then(|v| i128::try_from(v).ok())
                        .map(|v| -v)
                        .filter(|&v| kind.contains(v))
                    else {
                        self.report_error(SemanticError::IntegerLiteralRange, arm.span);
                        continue;
                    };
                    if !seen.insert(val) {
                        self.report_error(SemanticError::StructNameOrFieldDuplicate, arm.span);
                    }
                }
                WhenPattern::Variant { .. } => {
                    self.report_error(SemanticError::TypeMismatch, arm.span);
                }
            }
        }
        if !has_wildcard {
            let span = arms
                .last()
                .map_or(Span::point(Default::default()), |a| a.span);
            self.report_error(SemanticError::MissingReturnPath, span);
        }
    }
}
