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
        let (root, requested) = self.import_location(directory, path, span)?;

        let canonical = requested
            .canonicalize()
            .map_err(|_| module_error(ModuleError::ReadModule, span))?;
        if !canonical.starts_with(&root) {
            return Err(module_error(ModuleError::InvalidPath, span));
        }
        if !canonical.is_file() {
            return Err(module_error(ModuleError::ReadModule, span));
        }
        Ok((requested, canonical))
    }

    // ====== import_location ====== //

    fn import_location(
        &self,
        directory: &Path,
        path: &str,
        span: Span,
    ) -> Result<(PathBuf, PathBuf), Diagnostic> {
        let local = || (self.root.clone(), directory.join(path));
        let Some(standard) = &self.standard else {
            return Ok(local());
        };
        let suffix = Path::new(path).strip_prefix("std").ok();
        if suffix.is_none() && !directory.starts_with(standard) {
            return Ok(local());
        }
        if !standard.is_absolute() {
            return Err(module_error(ModuleError::InvalidPath, span));
        }
        let root = standard
            .canonicalize()
            .map_err(|_| module_error(ModuleError::ReadModule, span))?;
        let requested = match suffix {
            Some(name) => standard.join(name),
            None => directory.join(path),
        };
        Ok((root, requested))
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

#[cfg(test)]
mod tests {
    use super::Loader;
    use crate::module_system::{ProjectLimits, loading::initial_span};
    use std::path::Path;

    // ====== canonical_paths_must_stay_inside_the_selected_root ====== //

    #[test]
    fn canonical_paths_must_stay_inside_the_selected_root() {
        let project = Path::new(env!("CARGO_MANIFEST_DIR")).join("std");
        let entry = project.join("core/range.hpl");
        let mut loader = Loader::create_loader(&entry, ProjectLimits::default());
        loader.root = project.join("memory").canonicalize().unwrap();
        loader.standard = Some(project.clone());
        let span = initial_span();
        assert!(loader.resolve_path(0, "std/core/range.hpl", span).is_ok());
        assert!(
            loader
                .resolve_path(0, "std/../core/range.hpl", span)
                .is_err()
        );
        loader.standard = None;
        assert!(loader.resolve_path(0, "range.hpl", span).is_err());
        loader.root = project.canonicalize().unwrap();
        assert!(loader.resolve_path(0, "range.hpl", span).is_ok());
    }
}
