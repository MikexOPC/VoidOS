use crate::runtime::value::Value;
use std::collections::BTreeMap;

pub(super) struct Frame {
    pub function: usize,
    pub bindings: BTreeMap<usize, Value>,
    pub scopes: Vec<Vec<usize>>,
    pub loops: Vec<LoopState>,
    pub task_base: usize,
    pub value_base: usize,
}

#[derive(Clone, Copy)]
pub(super) struct LoopState {
    pub instruction: usize,
    pub task_base: usize,
    pub scope_depth: usize,
    pub iteration_scope_depth: usize,
}
