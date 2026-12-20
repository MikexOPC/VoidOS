use language_compiler::module_system::{Project, ProjectLimits, load_project};
use language_compiler::runtime::{
    ExecutionReport, IrExecutionLimits, RuntimeLimits, StreamChannel,
};
use std::io::Cursor;
use std::path::PathBuf;

pub(super) struct Fixture {
    pub directory: PathBuf,
}

impl Fixture {
    // ====== create_files ====== //
    pub fn create_files(name: &str, files: &[(&str, &str)]) -> Self {
        let directory = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("target/module_tests")
            .join(format!("{name}-{}", std::process::id()));
        for &(path, source) in files {
            let destination = directory.join(path);
            std::fs::create_dir_all(destination.parent().unwrap()).unwrap();
            std::fs::write(destination, source).unwrap();
        }
        Self { directory }
    }

    // ====== load_program ====== //
    pub fn load_program(&self, limits: ProjectLimits) -> Project {
        load_project(&self.directory.join("main.hpl"), limits)
    }

    // ====== render_errors ====== //
    pub fn render_errors(&self, project: &Project) -> String {
        project
            .read_diagnostics()
            .iter()
            .map(|error| project.render_error(error))
            .collect::<String>()
            .replace(self.directory.to_str().unwrap(), "<project>")
            .replace('\\', "/")
    }
}

pub(super) struct Observation {
    pub report: ExecutionReport,
    pub written: Vec<u8>,
    pub consumed: u64,
}

// ====== execute_ast ====== //
pub(super) fn execute_ast(project: &Project, input: &[u8], limits: RuntimeLimits) -> Observation {
    let mut reader = Cursor::new(input);
    let mut written = Vec::new();
    let report = project.execute_ast(
        limits,
        &mut StreamChannel {
            input: &mut reader,
            output: &mut written,
        },
    );
    Observation {
        report,
        written,
        consumed: reader.position(),
    }
}

// ====== execute_ir ====== //
pub(super) fn execute_ir(project: &Project, input: &[u8], limits: RuntimeLimits) -> Observation {
    let mut reader = Cursor::new(input);
    let mut written = Vec::new();
    let report = project.execute_ir(
        IrExecutionLimits {
            runtime: limits,
            ..IrExecutionLimits::default()
        },
        &mut StreamChannel {
            input: &mut reader,
            output: &mut written,
        },
    );
    Observation {
        report,
        written,
        consumed: reader.position(),
    }
}

// ====== compare_execution ====== //
pub(super) fn compare_execution(
    project: &Project,
    input: &[u8],
    limits: RuntimeLimits,
) -> Observation {
    let ast = execute_ast(project, input, limits);
    let ir = execute_ir(project, input, limits);
    assert_eq!(ast.report.output, ir.report.output);
    assert_eq!(ast.report.diagnostics, ir.report.diagnostics);
    assert_eq!(ast.written, ir.written);
    assert_eq!(ast.consumed, ir.consumed);
    ast
}

// ====== assert_output ====== //
pub(super) fn assert_output(fixture: &Fixture, expected: &str) {
    let project = fixture.load_program(ProjectLimits::default());
    assert!(
        project.read_diagnostics().is_empty(),
        "{}",
        fixture.render_errors(&project)
    );
    let observation = compare_execution(&project, b"", RuntimeLimits::default());
    assert!(observation.report.diagnostics.is_empty());
    assert_eq!(observation.report.output, expected);
    assert_eq!(observation.written, expected.as_bytes());
}
