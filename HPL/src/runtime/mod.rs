mod array;
mod buffer;
mod execution;
mod flow_execution;
mod frames;
mod input_output;
mod ir_execution;
pub use flow_execution::{FlowExecutionLimits, execute_flow_source, execute_flow_source_with_io};
pub(crate) use ir_execution::execute_ir_analysis_with_io;
pub use ir_execution::{IrExecutionLimits, execute_ir_source, execute_ir_source_with_io};
mod limits;
mod preflight;
mod state;
mod structure;
mod task;
mod text;
mod value;
use crate::diagnostics::Diagnostic;
use crate::parser::ParseLimits;
use crate::semantic_analysis::{AnalysisReport, analyze_source};
pub use input_output::{InputLimits, RuntimeChannel, StreamChannel};
pub use limits::RuntimeLimits;
use preflight::prepare_execution;
use state::Machine;

type ExecutionResult<T> = Result<T, Diagnostic>;

#[derive(Debug)]
pub struct ExecutionReport {
    pub output: String,
    pub diagnostics: Vec<Diagnostic>,
    pub exit_code: u8,
}

// ====== execute_source ====== //
pub fn execute_source(
    source: &str,
    parse_limits: ParseLimits,
    runtime_limits: RuntimeLimits,
) -> ExecutionReport {
    let mut input = std::io::empty();
    let mut output = std::io::sink();
    let mut channel = StreamChannel {
        input: &mut input,
        output: &mut output,
    };
    execute_source_with_io(source, parse_limits, runtime_limits, &mut channel)
}

// ====== execute_source_with_io ====== //
pub fn execute_source_with_io(
    source: &str,
    parse_limits: ParseLimits,
    runtime_limits: RuntimeLimits,
    channel: &mut dyn RuntimeChannel,
) -> ExecutionReport {
    let analysis = analyze_source(source, parse_limits);
    execute_analysis_with_io(&analysis, runtime_limits, channel)
}

// ====== execute_analysis_with_io ====== //
pub(crate) fn execute_analysis_with_io(
    analysis: &AnalysisReport,
    runtime_limits: RuntimeLimits,
    channel: &mut dyn RuntimeChannel,
) -> ExecutionReport {
    if !analysis.diagnostics.is_empty() {
        return ExecutionReport {
            output: String::new(),
            diagnostics: analysis.diagnostics.clone(),
            exit_code: 0,
        };
    }
    let prepared = match prepare_execution(analysis) {
        Ok(prepared) => prepared,
        Err(error) => {
            return ExecutionReport {
                output: String::new(),
                diagnostics: vec![error],
                exit_code: 0,
            };
        }
    };
    let mut machine = Machine::create_machine(analysis, &prepared, runtime_limits, channel);
    let diagnostics = machine.run_program().err().into_iter().collect();
    ExecutionReport {
        output: machine.output,
        diagnostics,
        exit_code: machine.exit_code,
    }
}
