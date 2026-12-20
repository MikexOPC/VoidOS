use super::{Loader, module_error};
use crate::diagnostics::{Diagnostic, ModuleError, Span};
use crate::module_system::{
    loading::Module,
    sources::{SourceFile, relocate_span},
};
use crate::parser::ParseReport;
use std::path::PathBuf;

impl Loader {
    // ====== store_source ====== //
    pub fn store_source(
        &mut self,
        path: PathBuf,
        text: String,
        span: Span,
    ) -> Result<usize, Diagnostic> {
        let identifier = self.loaded.modules.len();
        let offset = self
            .calculate_source_offset(identifier)
            .ok_or_else(|| module_error(ModuleError::ResourceLimit, span))?;
        offset
            .checked_add(text.len())
            .and_then(|end| end.checked_add(1))
            .ok_or_else(|| module_error(ModuleError::ResourceLimit, span))?;
        self.total_bytes = self
            .total_bytes
            .checked_add(text.len())
            .ok_or_else(|| module_error(ModuleError::ResourceLimit, span))?;
        let file = SourceFile { path, text, offset };
        if identifier == 0 {
            self.loaded.sources.files[0] = file;
        } else {
            self.loaded.sources.files.push(file);
        }
        Ok(identifier)
    }

    // ====== calculate_source_offset ====== //
    fn calculate_source_offset(&self, identifier: usize) -> Option<usize> {
        if identifier == 0 {
            return Some(0);
        }
        let file = self.loaded.sources.files.last()?;
        file.offset.checked_add(file.text.len())?.checked_add(1)
    }

    // ====== register_module ====== //
    pub fn register_module(&mut self, identifier: usize, canonical: PathBuf, report: ParseReport) {
        self.known.insert(canonical, identifier);
        self.heights.push(1);
        self.loaded.modules.push(Module {
            program: report.program,
            dependencies: Vec::new(),
        });
        for mut error in report.diagnostics {
            relocate_span(
                &mut error.span,
                self.loaded.sources.files[identifier].offset,
            );
            self.record_error(error);
        }
    }
}
