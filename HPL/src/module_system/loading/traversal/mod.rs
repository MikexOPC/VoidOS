mod completion;
use super::{Visit, module_error, state::Loader};
use crate::diagnostics::{Diagnostic, ModuleError, Span};
use crate::module_system::sources::relocate_span;

impl Loader {
    // ====== visit_modules ====== //
    pub fn visit_modules(&mut self, root: usize) {
        self.enter_module(root);
        while !self.pending.is_empty() && self.can_report_error() && !self.has_resource_error {
            if let Err(error) = self.visit_next_import() {
                self.record_error(error);
            }
        }
    }

    // ====== enter_module ====== //
    fn enter_module(&mut self, module: usize) {
        self.active.insert(module);
        self.pending.push(Visit {
            module,
            next_import: 0,
        });
        self.check_module_entry(module);
    }

    // ====== visit_next_import ====== //
    fn visit_next_import(&mut self) -> Result<(), Diagnostic> {
        let Some(visit) = self.pending.last_mut() else {
            return Ok(());
        };
        let module = visit.module;
        let Some(import) = self.loaded.modules[module]
            .program
            .imports
            .get(visit.next_import)
        else {
            self.complete_module(module);
            return Ok(());
        };
        visit.next_import += 1;
        let mut span = import.span;
        relocate_span(&mut span, self.loaded.sources.files[module].offset);
        let path = import.path.clone();
        self.visit_dependency(module, &path, span)
    }

    // ====== visit_dependency ====== //
    fn visit_dependency(
        &mut self,
        module: usize,
        requested: &str,
        span: Span,
    ) -> Result<(), Diagnostic> {
        let (path, canonical) = self.resolve_path(module, requested, span)?;
        let dependency = match self.known.get(&canonical) {
            Some(&identifier) => identifier,
            None => self.read_module(path, canonical, span)?,
        };
        if self.active.contains(&dependency) {
            return Err(self.report_cycle(dependency, span));
        }
        self.validate_dependency_depth(dependency, span)?;
        if self.edges.insert((module, dependency)) {
            self.loaded.modules[module]
                .dependencies
                .push((dependency, span));
        }
        if !self.completed.contains(&dependency) {
            self.enter_module(dependency);
        }
        Ok(())
    }

    // ====== validate_dependency_depth ====== //
    fn validate_dependency_depth(&self, dependency: usize, span: Span) -> Result<(), Diagnostic> {
        if self
            .pending
            .len()
            .checked_add(self.heights[dependency])
            .is_none_or(|depth| depth > self.limits.maximum_depth)
        {
            return Err(module_error(ModuleError::ResourceLimit, span));
        }
        Ok(())
    }
}
