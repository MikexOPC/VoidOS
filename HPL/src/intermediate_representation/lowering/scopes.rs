use super::{LoweringResult, classification::classify_declared_type, create_error, state::Builder};
use crate::diagnostics::{LoweringError, Span};
use crate::intermediate_representation::{
    AccessMode, Binding, BindingId, BindingOwner, PrimitiveType,
};

pub(super) struct BindingDeclaration<'source> {
    pub name: &'source str,
    pub declared_type: &'source str,
    pub is_constant: bool,
    pub owner: BindingOwner,
    pub access: AccessMode,
    pub span: Span,
}

impl<'analysis> Builder<'analysis> {
    // ====== enter_scope ====== //
    pub fn enter_scope(&mut self) {
        self.scopes.push(Vec::new());
    }

    // ====== leave_scope ====== //
    pub fn leave_scope(&mut self) {
        if let Some(names) = self.scopes.pop() {
            for name in names {
                if let Some(identifiers) = self.binding_ids.get_mut(name) {
                    identifiers.pop();
                }
                if self.binding_ids.get(name).is_some_and(Vec::is_empty) {
                    self.binding_ids.remove(name);
                }
            }
        }
    }

    // ====== declare_binding ====== //
    pub fn declare_binding(
        &mut self,
        declaration: BindingDeclaration<'analysis>,
    ) -> LoweringResult<BindingId> {
        let value_type = classify_declared_type(
            declaration.declared_type,
            &self.struct_ids,
            &self.enum_names,
            declaration.span,
        )?;
        if value_type == PrimitiveType::Void {
            return Err(create_error(LoweringError::Unsupported, declaration.span));
        }
        self.claim_node(declaration.span)?;
        let identifier = self.output.bindings.len();
        let scope = self
            .scopes
            .last_mut()
            .ok_or_else(|| create_error(LoweringError::Unsupported, declaration.span))?;
        scope.push(declaration.name);
        self.binding_ids
            .entry(declaration.name)
            .or_default()
            .push(identifier);
        self.output.bindings.push(Binding {
            name: declaration.name.to_owned(),
            value_type,
            is_constant: declaration.is_constant,
            access: declaration.access,
            owner: declaration.owner,
            span: declaration.span,
        });
        Ok(identifier)
    }

    // ====== resolve_binding ====== //
    pub fn resolve_binding(&self, name: &str, span: Span) -> LoweringResult<BindingId> {
        self.binding_ids
            .get(name)
            .and_then(|identifiers| identifiers.last())
            .copied()
            .ok_or_else(|| create_error(LoweringError::Unsupported, span))
    }
}
