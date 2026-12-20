use crate::intermediate_representation::{LoweringLimits, write_intermediate_program};
use crate::module_system::{ProjectLimits, load_project};
use std::io::{self, Write};
use std::path::Path;

// ====== execute_lowering ====== //
pub(super) fn execute_lowering(path: &Path) -> io::Result<bool> {
    let project = load_project(path, ProjectLimits::default());
    let report = project.lower_program(LoweringLimits::default());
    for diagnostic in &report.diagnostics {
        io::stderr()
            .lock()
            .write_all(project.render_error(diagnostic).as_bytes())?;
    }
    if let Some(program) = report.program {
        write_intermediate_program(&program, &mut io::stdout().lock())?;
    }
    Ok(report.diagnostics.is_empty())
}
