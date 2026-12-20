use crate::diagnostics::ModuleError;
use crate::module_system::loading::{LoadedModules, module_error};
use std::collections::BTreeMap;

pub(super) type ModuleDeclarations = BTreeMap<String, bool>;

// ====== collect_declarations ====== //
pub(super) fn collect_declarations(loaded: &LoadedModules) -> Vec<ModuleDeclarations> {
    loaded
        .modules
        .iter()
        .map(|module| {
            let mut names = ModuleDeclarations::new();
            for function in &module.program.functions {
                *names.entry(function.name.clone()).or_default() |= function.is_public;
            }
            for declaration in &module.program.structs {
                *names.entry(declaration.name.clone()).or_default() |= declaration.is_public;
            }
            for declaration in &module.program.enums {
                *names.entry(declaration.name.clone()).or_default() |= declaration.is_public;
            }
            names
        })
        .collect()
}

// ====== collect_symbols ====== //
pub(super) fn collect_symbols(
    loaded: &mut LoadedModules,
    declarations: &[ModuleDeclarations],
    module: usize,
    maximum_errors: usize,
) -> BTreeMap<String, usize> {
    let mut symbols = declarations[module]
        .keys()
        .map(|name| (name.clone(), module))
        .collect();
    for &(dependency, span) in &loaded.modules[module].dependencies {
        let has_conflict = import_symbols(&mut symbols, &declarations[dependency], dependency);
        if has_conflict && loaded.diagnostics.len() < maximum_errors {
            loaded
                .diagnostics
                .push(module_error(ModuleError::NameConflict, span));
        }
    }
    symbols
}

// ====== import_symbols ====== //
fn import_symbols(
    symbols: &mut BTreeMap<String, usize>,
    declarations: &ModuleDeclarations,
    owner: usize,
) -> bool {
    declarations
        .iter()
        .filter(|(_, is_public)| **is_public)
        .any(|(name, _)| *symbols.entry(name.clone()).or_insert(owner) != owner)
}
