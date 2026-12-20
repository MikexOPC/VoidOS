use super::{flow_error_kind, lower_program};
use language_compiler::diagnostics::ControlFlowError;
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowLimits, build_control_flow, convert_to_control_flow,
};
use std::fs;
use std::path::{Path, PathBuf};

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
        } else if path.extension().is_some_and(|extension| extension == "hpl") {
            found.push(path);
        }
    }
}

// ====== test_flow_converts_and_verifies_or_rejects_every_example ====== //
#[test]
fn test_flow_converts_and_verifies_or_rejects_every_example() {
    let mut examples = Vec::new();
    collect_examples(Path::new("examples"), &mut examples);
    let mut converted = 0;
    for path in examples {
        let source = fs::read_to_string(&path).expect("sorgente");
        let report = language_compiler::intermediate_representation::lower_source(
            &source,
            language_compiler::parser::ParseLimits::default(),
            language_compiler::intermediate_representation::LoweringLimits::default(),
        );
        let Some(program) = report.program else {
            continue;
        };
        match build_control_flow(&program, ControlFlowLimits::default()) {
            Ok(_) => converted += 1,
            Err(error) => {
                let is_move_example = path.ends_with("ownership/use_after_move.hpl")
                    || path.ends_with("structs/use_after_move.hpl");
                let expected = match is_move_example {
                    true => ControlFlowError::UseAfterMove,
                    false => ControlFlowError::Unsupported,
                };
                assert_eq!(error.kind, flow_error_kind(expected), "{}", path.display());
            }
        }
    }
    assert!(converted > 0);
}

// ====== test_flow_handles_long_short_circuit_chain_without_host_recursion ====== //
#[test]
fn test_flow_handles_long_short_circuit_chain_without_host_recursion() {
    let operands = vec!["a"; 200].join(" && ");
    let source = format!("int main() {{ bool a = true; bool b = {operands}; }}");
    let program = lower_program(&source);
    let flow = build_control_flow(&program, ControlFlowLimits::default()).expect("catena");
    assert!(flow.functions[0].blocks.len() > 3 * 199);
}

// ====== test_flow_handles_deeply_nested_branches_and_loops ====== //
#[test]
fn test_flow_handles_deeply_nested_branches_and_loops() {
    let depth = 20;
    let opening: String = (0..depth)
        .map(|index| {
            if index % 2 == 0 {
                "if (true) { ".to_owned()
            } else {
                "while (true) { ".to_owned()
            }
        })
        .collect();
    let closing = "} ".repeat(depth);
    let source = format!("int main() {{ {opening}{closing}}}");
    let program = lower_program(&source);
    build_control_flow(&program, ControlFlowLimits::default()).expect("annidamento");
}

// ====== test_flow_limits_blocks_created_by_control_flow ====== //
#[test]
fn test_flow_limits_blocks_created_by_control_flow() {
    let program = lower_program("int main() { int i = 0; while (i < 3) { i++; } }");
    let limits = ControlFlowLimits {
        maximum_blocks: 3,
        ..ControlFlowLimits::default()
    };
    let error = convert_to_control_flow(&program, limits).expect_err("limite dei blocchi");
    assert_eq!(error.kind, flow_error_kind(ControlFlowError::LimitExceeded));
}

// ====== test_flow_conversion_is_deterministic_with_control_flow ====== //
#[test]
fn test_flow_conversion_is_deterministic_with_control_flow() {
    let source = "int main() { int i = 0; for (int j = 0; j < 3 && i < 9; j++) { if (j == 1) { continue; } i++; } }";
    let program = lower_program(source);
    let first = convert_to_control_flow(&program, ControlFlowLimits::default());
    let second = convert_to_control_flow(&program, ControlFlowLimits::default());
    assert_eq!(first, second);
}
