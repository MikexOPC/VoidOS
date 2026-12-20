mod bindings;
mod functions;
mod loops;
use super::value::Value;
use crate::abstract_syntax_tree::StatementId;
use crate::semantic_analysis::ExpressionType;
use std::collections::BTreeMap;

#[derive(Clone)]
pub(super) struct Binding {
    pub value: Value,
    pub value_type: ExpressionType,
    pub is_constant: bool,
}

pub(super) struct Frame<'program> {
    pub function_index: usize,
    pub scopes: Vec<BTreeMap<&'program str, Binding>>,
    pub loops: Vec<LoopState>,
    pub task_base: usize,
    pub value_base: usize,
}

#[derive(Clone, Copy)]
pub(super) struct LoopState {
    pub statement: StatementId,
    pub task_base: usize,
    pub scope_depth: usize,
    pub iteration_scope_depth: usize,
}
