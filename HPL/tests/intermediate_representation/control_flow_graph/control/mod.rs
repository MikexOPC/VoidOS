mod short_circuit;
mod structures;
use super::convert_source;
use language_compiler::intermediate_representation::control_flow::ControlFlowGraph;

// ====== main_graph ====== //
fn main_graph(source: &str) -> ControlFlowGraph {
    let (program, mut flow) = convert_source(source);
    let main = program
        .functions
        .iter()
        .position(|function| function.is_entry_point)
        .expect("main presente");
    flow.functions.swap_remove(main)
}
