mod bindings;
mod control_flow;
mod evaluation;
mod frame;
pub(in crate::runtime) mod preflight;
mod state;
mod task;
use super::{ExecutionReport, RuntimeChannel, RuntimeLimits, StreamChannel};
use crate::intermediate_representation::lower_analysis;
use crate::intermediate_representation::{LoweringLimits, lower_source};
use crate::parser::ParseLimits;
use crate::semantic_analysis::AnalysisReport;

#[derive(Clone, Copy, Debug, Default)]
pub struct IrExecutionLimits {
    pub parsing: ParseLimits,
    pub lowering: LoweringLimits,
    pub runtime: RuntimeLimits,
}

// ====== execute_ir_source ====== //
pub fn execute_ir_source(source: &str, limits: IrExecutionLimits) -> ExecutionReport {
    execute_ir_source_with_io(
        source,
        limits,
        &mut StreamChannel {
            input: &mut std::io::empty(),
            output: &mut std::io::sink(),
        },
    )
}

// ====== execute_ir_source_with_io ====== //
pub fn execute_ir_source_with_io(
    source: &str,
    limits: IrExecutionLimits,
    channel: &mut dyn RuntimeChannel,
) -> ExecutionReport {
    let report = lower_source(source, limits.parsing, limits.lowering);
    execute_lowered_report(report, limits.runtime, channel)
}

// ====== execute_ir_analysis_with_io ====== //
pub(crate) fn execute_ir_analysis_with_io(
    analysis: &AnalysisReport,
    limits: IrExecutionLimits,
    channel: &mut dyn RuntimeChannel,
) -> ExecutionReport {
    let report = lower_analysis(analysis, limits.parsing.maximum_errors, limits.lowering);
    execute_lowered_report(report, limits.runtime, channel)
}

// ====== execute_lowered_report ====== //
fn execute_lowered_report(
    report: crate::intermediate_representation::LoweringReport,
    runtime_limits: RuntimeLimits,
    channel: &mut dyn RuntimeChannel,
) -> ExecutionReport {
    let Some(program) = report.program else {
        return ExecutionReport {
            output: String::new(),
            diagnostics: report.diagnostics,
            exit_code: 0,
        };
    };
    let prepared = match preflight::prepare_execution(&program) {
        Ok(prepared) => prepared,
        Err(error) => {
            return ExecutionReport {
                output: String::new(),
                diagnostics: vec![error],
                exit_code: 0,
            };
        }
    };
    let mut machine = state::Machine::create_machine(&program, &prepared, runtime_limits, channel);
    let diagnostics = machine.run_program().err().into_iter().collect();
    ExecutionReport {
        output: machine.output,
        diagnostics,
        exit_code: machine.exit_code,
    }
}
