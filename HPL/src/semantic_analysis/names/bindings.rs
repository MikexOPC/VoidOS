use super::expression_type::ExpressionType;
use crate::abstract_syntax_tree::ParameterAccess;
use std::collections::{BTreeMap, BTreeSet};

#[derive(Clone, Copy)]
pub(super) struct Binding {
    pub is_constant: bool,
    pub expression_type: ExpressionType,
    pub access: ParameterAccess,
}

#[derive(Default)]
pub(super) struct Bindings<'program> {
    pub entries: BTreeMap<&'program str, Vec<Binding>>,
    pub scopes: Vec<BTreeSet<&'program str>>,
}

impl<'program> Bindings<'program> {
    // ====== enter_scope ====== //
    pub fn enter_scope(&mut self) {
        self.scopes.push(BTreeSet::new());
    }

    // ====== leave_scope ====== //
    pub fn leave_scope(&mut self) {
        if let Some(names) = self.scopes.pop() {
            for name in names {
                if let Some(values) = self.entries.get_mut(name) {
                    values.pop();
                }
                if self.entries.get(name).is_some_and(Vec::is_empty) {
                    self.entries.remove(name);
                }
            }
        }
    }

    // ====== declare_binding ====== //
    pub fn declare_binding(&mut self, name: &'program str, binding: Binding) -> bool {
        let Some(scope) = self.scopes.last_mut() else {
            return false;
        };
        if !scope.insert(name) {
            return false;
        }
        self.entries.entry(name).or_default().push(binding);
        true
    }

    // ====== resolve_binding ====== //
    pub fn resolve_binding(&self, name: &str) -> Option<Binding> {
        self.entries
            .get(name)
            .and_then(|values| values.last())
            .copied()
    }
}
