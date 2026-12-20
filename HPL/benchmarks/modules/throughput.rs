mod fixtures;
use fixtures::{Fixture, create_fixture};
use language_compiler::module_system::{ProjectLimits, load_project};
use language_compiler::runtime::{
    ExecutionReport, IrExecutionLimits, RuntimeChannel, RuntimeLimits, StreamChannel,
};
use std::hint::black_box;
use std::time::Instant;

const REPETITIONS: usize = 10;
const FILE_COUNTS: &[usize] = &[1, 8, 32, 128];
type Executor =
    fn(&language_compiler::module_system::Project, &mut dyn RuntimeChannel) -> ExecutionReport;

// ====== main ====== //
fn main() {
    println!("files,repetitions,check_microseconds,ast_microseconds,ir_microseconds");
    for &file_count in FILE_COUNTS {
        let fixture = create_fixture(file_count);
        let check = measure_check(&fixture);
        let ast = measure_execution(&fixture, execute_ast);
        let ir = measure_execution(&fixture, execute_ir);
        println!("{file_count},{REPETITIONS},{check},{ast},{ir}");
    }
}

// ====== measure_check ====== //
fn measure_check(fixture: &Fixture) -> u128 {
    let start = Instant::now();
    for _ in 0..REPETITIONS {
        let project = load_project(black_box(&fixture.entry), ProjectLimits::default());
        assert!(project.read_diagnostics().is_empty());
        black_box(project);
    }
    start.elapsed().as_micros()
}

// ====== measure_execution ====== //
fn measure_execution(fixture: &Fixture, execute: Executor) -> u128 {
    let start = Instant::now();
    for _ in 0..REPETITIONS {
        let project = load_project(black_box(&fixture.entry), ProjectLimits::default());
        let report = execute(
            &project,
            &mut StreamChannel {
                input: &mut std::io::empty(),
                output: &mut std::io::sink(),
            },
        );
        assert!(report.diagnostics.is_empty());
        assert_eq!(report.output, fixture.expected);
        black_box(report);
    }
    start.elapsed().as_micros()
}

// ====== execute_ast ====== //
fn execute_ast(
    project: &language_compiler::module_system::Project,
    channel: &mut dyn RuntimeChannel,
) -> ExecutionReport {
    project.execute_ast(RuntimeLimits::default(), channel)
}

// ====== execute_ir ====== //
fn execute_ir(
    project: &language_compiler::module_system::Project,
    channel: &mut dyn RuntimeChannel,
) -> ExecutionReport {
    project.execute_ir(IrExecutionLimits::default(), channel)
}
