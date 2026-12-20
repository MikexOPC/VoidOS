use super::{Loader, module_error, relocate_span};
use crate::diagnostics::{Diagnostic, ModuleError, Span};

impl Loader {
    // ====== complete_module ====== //
    pub fn complete_module(&mut self, module: usize) {
        let maximum_child = self.loaded.modules[module]
            .dependencies
            .iter()
            .map(|&(dependency, _)| self.heights[dependency])
            .max()
            .unwrap_or(0);
        self.heights[module] = maximum_child.saturating_add(1);
        self.active.remove(&module);
        self.completed.insert(module);
        self.loaded.order.push(module);
        self.pending.pop();
    }

    // ====== check_module_entry ====== //
    pub fn check_module_entry(&mut self, module: usize) {
        if module == 0 {
            return;
        }
        let errors: Vec<_> = self.loaded.modules[module]
            .program
            .functions
            .iter()
            .filter(|function| function.is_entry_point)
            .map(|function| {
                let mut span = function.span;
                relocate_span(&mut span, self.loaded.sources.files[module].offset);
                module_error(ModuleError::ImportedMain, span)
            })
            .collect();
        for error in errors {
            self.record_error(error);
        }
    }

    // ====== report_cycle ====== //
    pub fn report_cycle(&mut self, dependency: usize, span: Span) -> Diagnostic {
        let mut chain: Vec<_> = self
            .pending
            .iter()
            .map(|visit| {
                self.loaded.sources.files[visit.module]
                    .path
                    .display()
                    .to_string()
            })
            .collect();
        chain.push(
            self.loaded.sources.files[dependency]
                .path
                .display()
                .to_string(),
        );
        self.loaded.sources.notes.push((
            span.start.byte_offset,
            format!("Catena: {}", chain.join(" -> ")),
        ));
        module_error(ModuleError::Cycle, span)
    }
}
