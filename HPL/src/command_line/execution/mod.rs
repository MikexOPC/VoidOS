mod ir_running;
mod limit_options;
mod running;
use crate::module_system::Project;
use crate::runtime::ExecutionReport;
use std::io::{self, Write};
use std::process::ExitCode;

pub(super) use ir_running::execute_ir_run;
pub(super) use running::execute_run;

// ====== write_argument_message ====== //
fn write_argument_message(message: &str) -> io::Result<ExitCode> {
    writeln!(io::stderr().lock(), "{message}")?;
    Ok(ExitCode::FAILURE)
}

// ====== finish_run ====== //
fn finish_run(project: &Project, report: &ExecutionReport) -> io::Result<ExitCode> {
    for diagnostic in &report.diagnostics {
        io::stderr()
            .lock()
            .write_all(project.render_error(diagnostic).as_bytes())?;
    }
    if report.diagnostics.is_empty() {
        return Ok(ExitCode::from(report.exit_code));
    }
    Ok(ExitCode::FAILURE)
}
