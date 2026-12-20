use super::limit_options::parse_run_request;
use super::{finish_run, write_argument_message};
use crate::module_system::{ProjectLimits, load_project};
use crate::runtime::{IrExecutionLimits, StreamChannel};
use std::ffi::OsString;
use std::io;
use std::process::ExitCode;

// ====== execute_ir_run ====== //
pub(crate) fn execute_ir_run(arguments: &[OsString]) -> io::Result<ExitCode> {
    let request = match parse_run_request(arguments) {
        Ok(request) => request,
        Err(message) => return write_argument_message(&message),
    };
    let project = load_project(&request.path, ProjectLimits::default());
    let report = project.execute_ir(
        IrExecutionLimits {
            runtime: request.limits,
            ..IrExecutionLimits::default()
        },
        &mut StreamChannel {
            input: &mut io::stdin().lock(),
            output: &mut io::stdout().lock(),
        },
    );
    finish_run(&project, &report)
}
