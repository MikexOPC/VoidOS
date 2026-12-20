use crate::diagnostics::{ControlFlowError, ErrorKind};
use crate::intermediate_representation::LoweringLimits;
use crate::intermediate_representation::control_flow::{ControlFlowLimits, build_control_flow};
use crate::module_system::{Project, ProjectLimits, load_project};
use std::io::{self, Write};
use std::path::Path;

const CHECK_SUCCESS: &str = "Controlli iniziali superati (controllo dei tipi parziale).\n";

// ====== execute_check ====== //
pub(super) fn execute_check(path: &Path) -> io::Result<bool> {
    let project = load_project(path, ProjectLimits::default());
    for warning in project.read_warnings() {
        writeln!(io::stderr().lock(), "{}", warning.message)?;
    }
    for diagnostic in project.read_diagnostics() {
        io::stderr()
            .lock()
            .write_all(project.render_error(diagnostic).as_bytes())?;
    }
    if !project.read_diagnostics().is_empty() {
        return Ok(false);
    }
    if !check_ownership(&project)? {
        return Ok(false);
    }
    io::stdout().lock().write_all(CHECK_SUCCESS.as_bytes())?;
    Ok(true)
}

// ====== check_ownership ====== //
fn check_ownership(project: &Project) -> io::Result<bool> {
    let report = project.lower_program(LoweringLimits::default());
    let Some(program) = report.program else {
        return Ok(true);
    };
    let Err(diagnostic) = build_control_flow(&program, ControlFlowLimits::default()) else {
        return Ok(true);
    };
    let is_partial_check = matches!(
        diagnostic.kind,
        ErrorKind::ControlFlow(ControlFlowError::Unsupported | ControlFlowError::LimitExceeded)
    );
    if is_partial_check {
        return Ok(true);
    }
    io::stderr()
        .lock()
        .write_all(project.render_error(&diagnostic).as_bytes())?;
    Ok(false)
}
