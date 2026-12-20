mod expansion;
mod parsing;
#[cfg(test)]
mod tests;

use crate::diagnostics::{Diagnostic, ErrorKind, Position, Span};
use crate::source_reader::{SourceLimits, read_source};
use expansion::{expand_pass, validate_expanded_depth};
use parsing::{
    ComponentSource, Components, MAXIMUM_COMPONENT_DEPTH, component_error, extract_definitions,
};
use std::collections::BTreeSet;
use std::path::{Path, PathBuf};

struct ComponentImports {
    root: PathBuf,
    visited: BTreeSet<PathBuf>,
    registry: Components,
    limits: SourceLimits,
}

// ====== create_imports ====== //
fn create_imports(
    directory: Option<&Path>,
    limits: SourceLimits,
) -> Result<ComponentImports, Diagnostic> {
    let root = directory
        .unwrap_or(Path::new("."))
        .canonicalize()
        .map_err(|_| component_error())?;
    Ok(ComponentImports {
        root,
        visited: BTreeSet::new(),
        registry: Components::new(),
        limits,
    })
}

// ====== expand_components ====== //
pub(super) fn expand_components(
    source: &str,
    directory: Option<&Path>,
    limits: SourceLimits,
) -> Result<String, Diagnostic> {
    let mut imports = create_imports(directory, limits)?;
    let mut current = extract_definitions(source, &mut imports.registry, limits)?;
    if let Some(directory) = directory {
        collect_imports(source, directory, &mut imports, 0)?;
    }
    for _ in 0..MAXIMUM_COMPONENT_DEPTH {
        let expanded = expand_pass(&current, &imports.registry, limits)?;
        if expanded == current {
            if !imports.registry.is_empty() {
                validate_expanded_depth(&expanded, limits)?;
            }
            return Ok(expanded);
        }
        if expanded.len() > limits.maximum_bytes {
            return Err(component_error());
        }
        current = expanded;
    }
    Err(component_error())
}

// ====== collect_imports ====== //
fn collect_imports(
    source: &str,
    directory: &Path,
    imports: &mut ComponentImports,
    depth: usize,
) -> Result<(), Diagnostic> {
    if depth >= MAXIMUM_COMPONENT_DEPTH || imports.visited.len() >= MAXIMUM_COMPONENT_DEPTH {
        return Err(component_error());
    }
    let document = ComponentSource::read(source, imports.limits)?;
    for index in 0..document.tokens.len().saturating_sub(2) {
        if document.word(index) != "#" || document.word(index + 1) != "use" {
            continue;
        }
        let path_text = document.word(index + 2).trim_matches('"');
        if !path_text.ends_with(".hpl") {
            continue;
        }
        read_import(&directory.join(path_text), imports, depth + 1)?;
    }
    Ok(())
}

// ====== read_import ====== //
fn read_import(
    path: &Path,
    imports: &mut ComponentImports,
    depth: usize,
) -> Result<(), Diagnostic> {
    let canonical = path
        .canonicalize()
        .map_err(|_| Diagnostic::new(ErrorKind::ReadFile, Span::point(Position::default())))?;
    if !canonical.starts_with(&imports.root) {
        return Err(component_error());
    }
    if !imports.visited.insert(canonical.clone()) {
        return Ok(());
    }
    let source = read_source(&canonical, imports.limits)?;
    extract_definitions(&source, &mut imports.registry, imports.limits)?;
    collect_imports(
        &source,
        canonical.parent().ok_or_else(component_error)?,
        imports,
        depth,
    )
}
