use super::super::compare_engines;
use language_compiler::runtime::RuntimeLimits;
use std::fs;
use std::path::{Path, PathBuf};

const EXAMPLE_STEP_LIMIT: usize = 20_000;

// ====== collect_examples ====== //
fn collect_examples(directory: &Path, found: &mut Vec<PathBuf>) {
    let mut entries: Vec<_> = fs::read_dir(directory)
        .expect("cartella degli esempi")
        .map(|entry| entry.expect("voce").path())
        .collect();
    entries.sort();
    for path in entries {
        if path.is_dir() {
            collect_examples(&path, found);
        } else if path.extension().is_some_and(|extension| extension == "hpl")
            && !path.components().any(|part| {
                part.as_os_str() == "ownership"
                    || part.as_os_str() == "structs"
                    || part.as_os_str() == "arrays"
                    || part.as_os_str() == "showcase"
                    || part.as_os_str() == "ui"
            })
        {
            found.push(path);
        }
    }
}

// ====== test_flow_agrees_with_ast_and_ir_on_every_example ====== //
#[test]
fn test_flow_agrees_with_ast_and_ir_on_every_example() {
    let mut examples = Vec::new();
    collect_examples(Path::new("examples"), &mut examples);
    let limits = RuntimeLimits {
        maximum_steps: EXAMPLE_STEP_LIMIT,
        ..RuntimeLimits::default()
    };
    assert!(examples.len() > 10);
    for path in examples {
        let source = fs::read_to_string(&path).expect("sorgente");
        compare_engines(&source, b"Ada\n36\n12\n7\n", limits);
        compare_engines(&source, b"", limits);
    }
}
