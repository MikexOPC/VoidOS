use crate::code_generator::{OptimizationLevel, compile_llvm_to_executable, emit_llvm_ir};
use crate::intermediate_representation::LoweringLimits;
use crate::intermediate_representation::control_flow::{ControlFlowLimits, build_control_flow};
use crate::module_system::{ProjectLimits, load_project};
use std::ffi::OsString;
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use std::process::ExitCode;

struct BuildOptions {
    source_path: PathBuf,
    output_path: Option<PathBuf>,
    emit_llvm: bool,
    optimization: OptimizationLevel,
}

// ====== execute_build ====== //
pub(super) fn execute_build(arguments: &[OsString]) -> io::Result<ExitCode> {
    let Some(options) = parse_build_options(arguments) else {
        io::stderr()
            .lock()
            .write_all(b"Argomenti non validi per build. Usa --help.\n")?;
        return Ok(ExitCode::FAILURE);
    };
    let project = load_project(&options.source_path, ProjectLimits::default());
    for warning in project.read_warnings() {
        writeln!(io::stderr().lock(), "{}", warning.message)?;
    }
    let report = project.lower_program(LoweringLimits::default());
    if !report.diagnostics.is_empty() {
        write_diagnostics(&project, &report.diagnostics)?;
        return Ok(ExitCode::FAILURE);
    }
    let Some(program) = report.program else {
        return Ok(ExitCode::FAILURE);
    };
    let flow = match build_control_flow(&program, ControlFlowLimits::default()) {
        Ok(flow) => flow,
        Err(diagnostic) => {
            write_diagnostics(&project, &[diagnostic])?;
            return Ok(ExitCode::FAILURE);
        }
    };
    let llvm_ir = match emit_llvm_ir(&program, &flow) {
        Ok(ir) => ir,
        Err(diagnostic) => {
            write_diagnostics(&project, &[diagnostic])?;
            return Ok(ExitCode::FAILURE);
        }
    };
    if options.emit_llvm {
        io::stdout().lock().write_all(llvm_ir.as_bytes())?;
        return Ok(ExitCode::SUCCESS);
    }
    let output_path = options
        .output_path
        .unwrap_or_else(|| default_output_path(&options.source_path));
    if let Err(diagnostic) =
        compile_llvm_to_executable(&llvm_ir, &output_path, options.optimization)
    {
        write_diagnostics(&project, &[diagnostic])?;
        return Ok(ExitCode::FAILURE);
    }
    Ok(ExitCode::SUCCESS)
}

// ====== parse_build_options ====== //
fn parse_build_options(arguments: &[OsString]) -> Option<BuildOptions> {
    let mut source_path = None;
    let mut output_path = None;
    let mut emit_llvm = false;
    let mut optimization = OptimizationLevel::Speed;
    let mut index = 0;
    while index < arguments.len() {
        match arguments[index].to_str() {
            Some("--emit-llvm") => emit_llvm = true,
            Some("--no-opt") => optimization = OptimizationLevel::None,
            Some("-o") => {
                index += 1;
                output_path = Some(PathBuf::from(arguments.get(index)?));
            }
            Some(flag) if flag.starts_with('-') => return None,
            _ => {
                if source_path.is_some() {
                    return None;
                }
                source_path = Some(PathBuf::from(&arguments[index]));
            }
        }
        index += 1;
    }
    Some(BuildOptions {
        source_path: source_path?,
        output_path,
        emit_llvm,
        optimization,
    })
}

// ====== default_output_path ====== //
fn default_output_path(source_path: &Path) -> PathBuf {
    if cfg!(windows) {
        source_path.with_extension("exe")
    } else {
        source_path.with_extension("")
    }
}

// ====== write_diagnostics ====== //
fn write_diagnostics(
    project: &crate::module_system::Project,
    diagnostics: &[crate::diagnostics::Diagnostic],
) -> io::Result<()> {
    let mut stderr = io::stderr().lock();
    for diagnostic in diagnostics {
        stderr.write_all(project.render_error(diagnostic).as_bytes())?;
    }
    Ok(())
}
