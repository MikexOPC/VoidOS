use super::{module_error, state::Loader};
use crate::diagnostics::{Diagnostic, ModuleError, Span};
use std::path::{Component, Path, PathBuf};

impl Loader {
    // ====== resolve_path ====== //
    pub fn resolve_path(
        &self,
        module: usize,
        path: &str,
        span: Span,
    ) -> Result<(PathBuf, PathBuf), Diagnostic> {
        if !is_module_path(path) {
            return Err(module_error(ModuleError::InvalidPath, span));
        }
        let directory = self.loaded.sources.files[module]
            .path
            .parent()
            .unwrap_or(Path::new(""));
        let requested = directory.join(path);
        let canonical = requested
            .canonicalize()
            .map_err(|_| module_error(ModuleError::ReadModule, span))?;
        if !canonical.starts_with(&self.root) {
            return Err(module_error(ModuleError::InvalidPath, span));
        }
        if !canonical.is_file() {
            return Err(module_error(ModuleError::ReadModule, span));
        }
        Ok((requested, canonical))
    }
}

// ====== is_module_path ====== //
fn is_module_path(path: &str) -> bool {
    !path.is_empty()
        && !path.contains(['\\', ':', '\0'])
        && !path.split('/').any(|component| component == "..")
        && path.ends_with(".hpl")
        && Path::new(path)
            .components()
            .all(|component| matches!(component, Component::Normal(_) | Component::CurDir))
}
