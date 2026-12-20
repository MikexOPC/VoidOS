mod parsing;
mod storage;
use super::{module_error, state::Loader};
use crate::diagnostics::{Diagnostic, ErrorKind, ModuleError, Span};
use crate::parser::ParseReport;
use crate::source_reader::read_source;
use std::path::{Path, PathBuf};

impl Loader {
    // ====== read_module ====== //
    pub fn read_module(
        &mut self,
        path: PathBuf,
        canonical: PathBuf,
        span: Span,
    ) -> Result<usize, Diagnostic> {
        self.validate_module(&canonical, span)?;
        let (mut text, mut errors) = self.read_module_text(&canonical, span)?;
        if errors.is_empty() {
            match crate::ui::preprocess_ui_source(
                &text,
                canonical.parent(),
                self.limits.parsing.source,
            ) {
                Ok(ui_output) => {
                    text = ui_output.source;
                    self.loaded.warnings.extend(ui_output.warnings);
                }
                Err(error) => errors.push(error),
            }
        }
        let identifier = self.store_source(path, text, span)?;
        let report = if errors.is_empty() {
            self.parse_module(identifier)
        } else {
            ParseReport {
                program: Default::default(),
                diagnostics: errors,
            }
        };
        self.register_module(identifier, canonical, report);
        Ok(identifier)
    }

    // ====== validate_module ====== //
    fn validate_module(&self, canonical: &Path, span: Span) -> Result<(), Diagnostic> {
        if self.loaded.modules.len() >= self.limits.maximum_files
            || self.pending.len() >= self.limits.maximum_depth
        {
            return Err(module_error(ModuleError::ResourceLimit, span));
        }
        if !canonical.is_file() {
            let kind = if self.loaded.modules.is_empty() {
                ErrorKind::ReadFile
            } else {
                ErrorKind::Module(ModuleError::ReadModule)
            };
            return Err(Diagnostic::new(kind, span));
        }
        Ok(())
    }

    // ====== read_module_text ====== //
    fn read_module_text(
        &self,
        canonical: &Path,
        span: Span,
    ) -> Result<(String, Vec<Diagnostic>), Diagnostic> {
        let mut limits = self.limits.parsing.source;
        limits.maximum_bytes = limits
            .maximum_bytes
            .min(self.limits.maximum_bytes.saturating_sub(self.total_bytes));
        match read_source(canonical, limits) {
            Ok(text) => Ok((text, Vec::new())),
            Err(error)
                if error.kind == ErrorKind::SourceLimit
                    && limits.maximum_bytes < self.limits.parsing.source.maximum_bytes =>
            {
                Err(module_error(ModuleError::ResourceLimit, span))
            }
            Err(error) if error.kind == ErrorKind::ReadFile && !self.loaded.modules.is_empty() => {
                Err(module_error(ModuleError::ReadModule, span))
            }
            Err(error) => Ok((String::new(), vec![error])),
        }
    }
}
