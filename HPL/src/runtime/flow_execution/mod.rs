mod arithmetic;
mod bindings;
mod calls;
mod fields;
mod machine;
mod steps;
use super::ir_execution::preflight::prepare_execution;
use super::{ExecutionReport, RuntimeChannel, RuntimeLimits, StreamChannel};
use crate::diagnostics::Diagnostic;
use crate::intermediate_representation::control_flow::{ControlFlowLimits, build_control_flow};
use crate::intermediate_representation::{LoweringLimits, lower_source};
use crate::parser::ParseLimits;

#[derive(Clone, Copy, Debug, Default)]
pub struct FlowExecutionLimits {
    pub parsing: ParseLimits,
    pub lowering: LoweringLimits,
    pub flow: ControlFlowLimits,
    pub runtime: RuntimeLimits,
}

// ====== execute_flow_source ====== //
pub fn execute_flow_source(source: &str, limits: FlowExecutionLimits) -> ExecutionReport {
    execute_flow_source_with_io(
        source,
        limits,
        &mut StreamChannel {
            input: &mut std::io::empty(),
            output: &mut std::io::sink(),
        },
    )
}

// ====== execute_flow_source_with_io ====== //
pub fn execute_flow_source_with_io(
    source: &str,
    limits: FlowExecutionLimits,
    channel: &mut dyn RuntimeChannel,
) -> ExecutionReport {
    let report = lower_source(source, limits.parsing, limits.lowering);
    let Some(program) = report.program else {
        return create_failure(report.diagnostics);
    };
    let flow = match build_control_flow(&program, limits.flow) {
        Ok(flow) => flow,
        Err(error) => return create_failure(vec![error]),
    };
    let prepared = match prepare_execution(&program) {
        Ok(prepared) => prepared,
        Err(error) => return create_failure(vec![error]),
    };
    let mut machine =
        machine::Machine::create_machine((&program, &flow, &prepared), limits.runtime, channel);
    let diagnostics = machine.run_program().err().into_iter().collect();
    ExecutionReport {
        output: machine.output,
        diagnostics,
        exit_code: machine.exit_code,
    }
}

// ====== create_failure ====== //
fn create_failure(diagnostics: Vec<Diagnostic>) -> ExecutionReport {
    ExecutionReport {
        output: String::new(),
        diagnostics,
        exit_code: 0,
    }
}
