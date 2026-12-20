mod limits;
mod linking;
mod loading;
mod sources;
use crate::diagnostics::Diagnostic;
use crate::intermediate_representation::{LoweringLimits, LoweringReport, lower_analysis};
use crate::runtime::{ExecutionReport, IrExecutionLimits, RuntimeChannel, RuntimeLimits};
use crate::semantic_analysis::{AnalysisReport, analyze_program};
pub use limits::ProjectLimits;
use std::path::Path;

pub struct Project {
    analysis: AnalysisReport,
    sources: sources::SourceMap,
    warnings: Vec<crate::ui::style_parser::StyleWarning>,
    limits: ProjectLimits,
}

// ====== load_project ====== //
pub fn load_project(path: &Path, limits: ProjectLimits) -> Project {
    let mut loaded = loading::load_modules(path, limits);
    let program = linking::link_modules(&mut loaded, limits);
    let analysis = if loaded.diagnostics.is_empty() {
        analyze_program(program, limits.parsing)
    } else {
        AnalysisReport {
            program,
            expression_types: Vec::new(),
            copyable_structs: Vec::new(),
            diagnostics: loaded.diagnostics,
        }
    };
    Project {
        analysis,
        sources: loaded.sources,
        warnings: loaded.warnings,
        limits,
    }
}

impl Project {
    // ====== read_warnings ====== //
    pub fn read_warnings(&self) -> &[crate::ui::style_parser::StyleWarning] {
        &self.warnings
    }

    // ====== read_diagnostics ====== //
    pub fn read_diagnostics(&self) -> &[Diagnostic] {
        &self.analysis.diagnostics
    }

    // ====== render_error ====== //
    pub fn render_error(&self, diagnostic: &Diagnostic) -> String {
        self.sources.render_error(diagnostic)
    }

    // ====== lower_program ====== //
    pub fn lower_program(&self, limits: LoweringLimits) -> LoweringReport {
        lower_analysis(&self.analysis, self.limits.parsing.maximum_errors, limits)
    }

    // ====== execute_ast ====== //
    pub fn execute_ast(
        &self,
        limits: RuntimeLimits,
        channel: &mut dyn RuntimeChannel,
    ) -> ExecutionReport {
        crate::runtime::execute_analysis_with_io(&self.analysis, limits, channel)
    }

    // ====== execute_ir ====== //
    pub fn execute_ir(
        &self,
        limits: IrExecutionLimits,
        channel: &mut dyn RuntimeChannel,
    ) -> ExecutionReport {
        crate::runtime::execute_ir_analysis_with_io(&self.analysis, limits, channel)
    }
}
