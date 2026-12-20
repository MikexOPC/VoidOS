mod moves;
mod shapes;
mod structs;
use super::lower_program;
use language_compiler::diagnostics::{ControlFlowError, Diagnostic, ErrorKind};
use language_compiler::intermediate_representation::control_flow::{
    ControlFlowLimits, build_control_flow,
};

const DECLARATIONS: &str = "function void consuma(buffer dati) { } function void leggi(&buffer dati) { } function void scrivi(&let buffer dati) { } ";

// ====== check_main ====== //
fn check_main(body: &str) -> Result<(), Diagnostic> {
    let source = format!("{DECLARATIONS}int main() {{ {body} }}");
    let program = lower_program(&source);
    build_control_flow(&program, ControlFlowLimits::default()).map(|_| ())
}

// ====== error_kind_of ====== //
fn error_kind_of(result: Result<(), Diagnostic>) -> Option<ControlFlowError> {
    result.err().map(|diagnostic| match diagnostic.kind {
        ErrorKind::ControlFlow(kind) => kind,
        other => panic!("errore inatteso: {other:?}"),
    })
}
