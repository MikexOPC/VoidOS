use language_compiler::intermediate_representation::{
    IntermediateProgram, LoweringLimits, lower_source, write_intermediate_program,
};
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;
use std::hint::black_box;
use std::time::Instant;

const REPETITIONS: usize = 10;
const COUNTS: &[usize] = &[100, 1000, 5000];

// ====== main ====== //
fn main() {
    println!(
        "source_bytes,bindings,nodes,repetitions,check_microseconds,lower_microseconds,dump_microseconds"
    );
    for &count in COUNTS {
        let declarations: String = (0..count)
            .map(|index| format!("int numero_{index} = 1;\n"))
            .collect();
        let source = format!("int main() {{\n{declarations}}}");
        let check_elapsed = measure_check(&source);
        let lower_elapsed = measure_lowering(&source, count);
        let program = lower_source(&source, ParseLimits::default(), LoweringLimits::default())
            .program
            .unwrap();
        let dump_elapsed = measure_dump(&program);
        println!(
            "{},{count},{},{REPETITIONS},{check_elapsed},{lower_elapsed},{dump_elapsed}",
            source.len(),
            count * 3 + 2
        );
    }
}

// ====== measure_check ====== //
fn measure_check(source: &str) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        assert!(check_source(black_box(source), ParseLimits::default()).is_empty());
    }
    started.elapsed().as_micros()
}

// ====== measure_lowering ====== //
fn measure_lowering(source: &str, binding_count: usize) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let report = lower_source(
            black_box(source),
            ParseLimits::default(),
            LoweringLimits::default(),
        );
        assert!(report.diagnostics.is_empty());
        let program = report.program.unwrap();
        assert_eq!(program.bindings.len(), binding_count);
        let nodes = program.bindings.len()
            + program.expressions.len()
            + program.instructions.len()
            + program.functions.len();
        assert_eq!(nodes, binding_count * 3 + 2);
    }
    started.elapsed().as_micros()
}

// ====== measure_dump ====== //
fn measure_dump(program: &IntermediateProgram) -> u128 {
    let started = Instant::now();
    for _ in 0..REPETITIONS {
        let mut output = Vec::new();
        write_intermediate_program(black_box(program), &mut output).unwrap();
        black_box(output);
    }
    started.elapsed().as_micros()
}
