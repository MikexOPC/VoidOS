use super::{CanonicalPaths, LoadedModules, Visit};
use crate::diagnostics::Diagnostic;
use crate::module_system::{
    ProjectLimits,
    sources::{SourceFile, SourceMap},
};
use std::collections::BTreeSet;
use std::path::{Path, PathBuf};

pub(super) struct Loader {
    pub loaded: LoadedModules,
    pub limits: ProjectLimits,
    pub root: PathBuf,
    pub standard: Option<PathBuf>,
    pub known: CanonicalPaths,
    pub active: BTreeSet<usize>,
    pub completed: BTreeSet<usize>,
    pub heights: Vec<usize>,
    pub edges: BTreeSet<(usize, usize)>,
    pub pending: Vec<Visit>,
    pub total_bytes: usize,
    pub total_tokens: usize,
    pub total_nodes: usize,
    pub has_resource_error: bool,
}

impl Loader {
    // ====== create_loader ====== //
    pub fn create_loader(path: &Path, limits: ProjectLimits) -> Self {
        Self {
            loaded: LoadedModules {
                modules: Vec::new(),
                order: Vec::new(),
                diagnostics: Vec::new(),
                warnings: Vec::new(),
                sources: SourceMap {
                    files: vec![SourceFile {
                        path: path.to_path_buf(),
                        text: String::new(),
                        offset: 0,
                    }],
                    notes: Vec::new(),
                },
            },
            limits,
            root: PathBuf::new(),
            standard: std::env::var_os("HPL_STD_ROOT").map(PathBuf::from),
            known: CanonicalPaths::new(),
            active: BTreeSet::new(),
            completed: BTreeSet::new(),
            heights: Vec::new(),
            edges: BTreeSet::new(),
            pending: Vec::new(),
            total_bytes: 0,
            total_tokens: 0,
            total_nodes: 0,
            has_resource_error: false,
        }
    }

    // ====== record_error ====== //
    pub fn record_error(&mut self, error: Diagnostic) {
        self.has_resource_error |= error.kind
            == crate::diagnostics::ErrorKind::Module(
                crate::diagnostics::ModuleError::ResourceLimit,
            );
        if self.can_report_error() {
            self.loaded.diagnostics.push(error);
        }
    }

    // ====== can_report_error ====== //
    pub fn can_report_error(&self) -> bool {
        self.loaded.diagnostics.len() < self.limits.parsing.maximum_errors.max(1)
    }
}
