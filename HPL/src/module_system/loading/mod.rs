mod paths;
mod reading;
mod state;
mod traversal;
use super::{ProjectLimits, sources::SourceMap};
use crate::abstract_syntax_tree::Program;
use crate::diagnostics::{Diagnostic, ErrorKind, ModuleError, Position, Span};
use state::Loader;
use std::path::{Path, PathBuf};

pub(super) struct Module {
    pub program: Program,
    pub dependencies: Vec<(usize, Span)>,
}

pub(super) struct LoadedModules {
    pub modules: Vec<Module>,
    pub order: Vec<usize>,
    pub sources: SourceMap,
    pub diagnostics: Vec<Diagnostic>,
    pub warnings: Vec<crate::ui::style_parser::StyleWarning>,
}

// ====== load_modules ====== //
pub(super) fn load_modules(path: &Path, limits: ProjectLimits) -> LoadedModules {
    let mut loader = Loader::create_loader(path, limits);
    match path.canonicalize() {
        Ok(canonical) => {
            loader.root = canonical.parent().unwrap_or(Path::new("")).to_path_buf();
            match loader.read_module(path.to_path_buf(), canonical, initial_span()) {
                Ok(identifier) => loader.visit_modules(identifier),
                Err(error) => loader.record_error(error),
            }
        }
        Err(_) => loader.record_error(Diagnostic::new(ErrorKind::ReadFile, initial_span())),
    }
    loader.loaded
}

// ====== initial_span ====== //
fn initial_span() -> Span {
    Span::point(Position::default())
}

// ====== module_error ====== //
pub(super) fn module_error(error: ModuleError, span: Span) -> Diagnostic {
    Diagnostic::new(ErrorKind::Module(error), span)
}

pub(super) struct Visit {
    pub module: usize,
    pub next_import: usize,
}

pub(super) type CanonicalPaths = std::collections::BTreeMap<PathBuf, usize>;
