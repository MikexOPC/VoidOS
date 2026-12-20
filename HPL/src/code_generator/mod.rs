mod composites;
mod emitter;
mod functions;
mod operations;
mod runtime_support;
mod types;
use crate::diagnostics::{CodegenError, Diagnostic, Position, Span};
use crate::intermediate_representation::control_flow::{
    ControlFlowLimits, ControlFlowProgram, build_control_flow,
};
use crate::intermediate_representation::{
    IntermediateProgram, LoweringLimits, lower_analysis, lower_source,
};
use crate::parser::ParseLimits;
use crate::semantic_analysis::AnalysisReport;
use emitter::LlvmEmitter;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;
use types::create_error;

const DEFAULT_MSYS_CLANG: &str = r"C:\msys64\ucrt64\bin\clang.exe";

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum OptimizationLevel {
    None,
    Speed,
}

// ====== emit_llvm_ir ====== //
pub fn emit_llvm_ir(
    program: &IntermediateProgram,
    flow: &ControlFlowProgram,
) -> Result<String, Diagnostic> {
    let mut emitter = LlvmEmitter::new(program, flow);
    emitter.emit_module()
}

// ====== emit_llvm_from_analysis ====== //
pub fn emit_llvm_from_analysis(
    analysis: &AnalysisReport,
    lowering_limits: LoweringLimits,
    flow_limits: ControlFlowLimits,
) -> Result<String, Vec<Diagnostic>> {
    if !analysis.diagnostics.is_empty() {
        return Err(analysis.diagnostics.clone());
    }
    let lowered = lower_analysis(
        analysis,
        ParseLimits::default().maximum_errors,
        lowering_limits,
    );
    if !lowered.diagnostics.is_empty() {
        return Err(lowered.diagnostics);
    }
    let Some(program) = lowered.program else {
        return Err(vec![create_error(
            CodegenError::Unsupported,
            Span::point(Position::default()),
        )]);
    };
    let flow = build_control_flow(&program, flow_limits).map_err(|err| vec![err])?;
    emit_llvm_ir(&program, &flow).map_err(|err| vec![err])
}

// ====== emit_llvm_source ====== //
pub fn emit_llvm_source(
    source: &str,
    parse_limits: ParseLimits,
    lowering_limits: LoweringLimits,
    flow_limits: ControlFlowLimits,
) -> Result<String, Vec<Diagnostic>> {
    let lowered = lower_source(source, parse_limits, lowering_limits);
    if !lowered.diagnostics.is_empty() {
        return Err(lowered.diagnostics);
    }
    let Some(program) = lowered.program else {
        return Err(vec![create_error(
            CodegenError::Unsupported,
            Span::point(Position::default()),
        )]);
    };
    let flow = build_control_flow(&program, flow_limits).map_err(|err| vec![err])?;
    emit_llvm_ir(&program, &flow).map_err(|err| vec![err])
}

// ====== find_clang_binary ====== //
pub fn find_clang_binary() -> Option<PathBuf> {
    if let Ok(path) = std::env::var("HPL_CLANG")
        && Path::new(&path).is_file()
    {
        return Some(PathBuf::from(path));
    }
    let msys = Path::new(DEFAULT_MSYS_CLANG);
    if msys.is_file() {
        return Some(msys.to_path_buf());
    }
    Some(PathBuf::from("clang"))
}

// ====== hash_runtime_source ====== //
fn hash_runtime_source(source: &str, opt_flag: &str) -> u64 {
    let mut hash: u64 = 0xcbf29ce484222325;
    for byte in source.as_bytes().iter().chain(opt_flag.as_bytes()) {
        hash ^= u64::from(*byte);
        hash = hash.wrapping_mul(0x100000001b3);
    }
    hash
}

// ====== ensure_cached_runtime_object ====== //
fn ensure_cached_runtime_object(
    clang: &Path,
    source: &str,
    prefix: &str,
    opt_flag: &str,
) -> Option<PathBuf> {
    let hash = hash_runtime_source(source, opt_flag);
    let cache_dir = std::env::temp_dir().join("hpl_rt_cache");
    let _ = fs::create_dir_all(&cache_dir);
    let obj_path = cache_dir.join(format!("hpl_{prefix}_{hash:016x}.o"));
    if obj_path.is_file() {
        return Some(obj_path);
    }
    let pid = std::process::id();
    let tmp_c = cache_dir.join(format!("hpl_{prefix}_{hash:016x}_{pid}.c"));
    let tmp_o = cache_dir.join(format!("hpl_{prefix}_{hash:016x}_{pid}.o"));
    fs::write(&tmp_c, source).ok()?;
    let compiled = Command::new(clang)
        .arg(opt_flag)
        .arg("-c")
        .arg(&tmp_c)
        .arg("-o")
        .arg(&tmp_o)
        .output()
        .ok()
        .is_some_and(|out| out.status.success());
    let _ = fs::remove_file(&tmp_c);
    if !compiled {
        let _ = fs::remove_file(&tmp_o);
        return None;
    }
    if fs::rename(&tmp_o, &obj_path).is_err() {
        let _ = fs::remove_file(&tmp_o);
    }
    obj_path.is_file().then_some(obj_path)
}

// ====== compile_llvm_to_executable ====== //
pub fn compile_llvm_to_executable(
    llvm_ir: &str,
    output_path: &Path,
    optimization: OptimizationLevel,
) -> Result<(), Diagnostic> {
    let clang = find_clang_binary().ok_or_else(|| {
        create_error(
            CodegenError::ToolchainFailed,
            Span::point(Position::default()),
        )
    })?;
    let ir_path = output_path.with_extension("hpl.tmp.ll");
    fs::write(&ir_path, llvm_ir).map_err(|_| {
        create_error(
            CodegenError::ToolchainFailed,
            Span::point(Position::default()),
        )
    })?;
    let opt_flag = match optimization {
        OptimizationLevel::None => "-O0",
        OptimizationLevel::Speed => "-O2",
    };
    let rt_cached =
        ensure_cached_runtime_object(&clang, runtime_support::HPL_RUNTIME_C, "rt", opt_flag);
    let rt_fallback = output_path.with_extension("hpl.tmp.rt.c");
    if rt_cached.is_none() && fs::write(&rt_fallback, runtime_support::HPL_RUNTIME_C).is_err() {
        let _ = fs::remove_file(&ir_path);
        return Err(create_error(
            CodegenError::ToolchainFailed,
            Span::point(Position::default()),
        ));
    }
    let uses_ui = llvm_ir.contains("call void @hpl_ui_open");
    let ui_cached = if uses_ui {
        ensure_cached_runtime_object(
            &clang,
            runtime_support::ui_runtime::HPL_UI_RUNTIME_C,
            "ui",
            opt_flag,
        )
    } else {
        None
    };
    let ui_fallback = output_path.with_extension("hpl.tmp.ui.c");
    if uses_ui
        && ui_cached.is_none()
        && fs::write(&ui_fallback, runtime_support::ui_runtime::HPL_UI_RUNTIME_C).is_err()
    {
        let _ = fs::remove_file(&ir_path);
        let _ = fs::remove_file(&rt_fallback);
        return Err(create_error(
            CodegenError::ToolchainFailed,
            Span::point(Position::default()),
        ));
    }
    let mut command = Command::new(&clang);
    command
        .arg(opt_flag)
        .arg("-Wno-override-module")
        .arg(&ir_path)
        .arg(rt_cached.as_deref().unwrap_or(&rt_fallback));
    if uses_ui {
        command.arg(ui_cached.as_deref().unwrap_or(&ui_fallback));
        if cfg!(windows) {
            command.arg("-lgdi32").arg("-luser32");
        }
    }
    let status = command.arg("-o").arg(output_path).output();
    let _ = fs::remove_file(&ir_path);
    if rt_cached.is_none() {
        let _ = fs::remove_file(&rt_fallback);
    }
    if uses_ui && ui_cached.is_none() {
        let _ = fs::remove_file(&ui_fallback);
    }
    match status {
        Ok(output) if output.status.success() => Ok(()),
        _ => Err(create_error(
            CodegenError::ToolchainFailed,
            Span::point(Position::default()),
        )),
    }
}
