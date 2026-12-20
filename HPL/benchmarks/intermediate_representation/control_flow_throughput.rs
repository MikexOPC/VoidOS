use language_compiler::intermediate_representation::control_flow::{
    ControlFlowLimits, ControlFlowProgram, convert_to_control_flow, verify_control_flow,
};
use language_compiler::intermediate_representation::{
    IntermediateProgram, LoweringLimits, lower_source,
};
use language_compiler::parser::ParseLimits;
use std::hint::black_box;
use std::time::Instant;

const REPETITIONS: usize = 10;
const COUNTS: &[usize] = &[100, 500, 1000, 2000];

// ====== main ====== //
fn main() {
    println!(
        "source_bytes,loops,ir_nodes,blocks,steps,temporaries,repetitions,convert_microseconds,verify_microseconds"
    );
    for &count in COUNTS {
        let body: String = (0..count)
            .map(|_| "while (i < 3 && j != 2) { if (i == 1) { i++; } else { j++; } }\n")
            .collect();
        let source = format!("int main() {{\nint i = 0;\nint j = 0;\n{body}}}");
        let program = lower_source(&source, ParseLimits::default(), LoweringLimits::default())
            .program
            .expect("IR completa");
        let convert_elapsed = measure_conversion(&program);
        let flow = convert_to_control_flow(&program, ControlFlowLimits::default()).unwrap();
        let verify_elapsed = measure_verification(&program, &flow);
        let graph = &flow.functions[0];
        let steps: usize = graph.blocks.iter().map(|block| block.steps.len()).sum();
        let ir_nodes = program.bindings.len()
            + program.expressions.len()
            + program.instructions.len()
            + program.functions.len();
        println!(
            "{},{count},{ir_nodes},{},{steps},{},{REPETITIONS},{convert_elapsed},{verify_elapsed}",
            source.len(),
            graph.blocks.len(),
            graph.temporaries.len()
        );
    }
}

// ====== measure_conversion ====== //
fn measure_conversion(program: &IntermediateProgram) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let flow = convert_to_control_flow(black_box(program), ControlFlowLimits::default());
        black_box(flow.unwrap());
    }
    started.elapsed().as_micros()
}

// ====== measure_verification ====== //
fn measure_verification(program: &IntermediateProgram, flow: &ControlFlowProgram) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let result = verify_control_flow(
            black_box(program),
            black_box(flow),
            ControlFlowLimits::default(),
        );
        result.unwrap();
    }
    started.elapsed().as_micros()
}
