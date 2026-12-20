mod command_line;

use language_compiler::{
    code_generator, diagnostics, intermediate_representation, lexer, module_system, parser,
    runtime, source_reader,
};
use std::io::{self, Write};
use std::process::ExitCode;

// ====== main ====== //
fn main() -> ExitCode {
    match command_line::execute_command(std::env::args_os().skip(1)) {
        Ok(exit_code) => exit_code,
        Err(error) => {
            let _ = writeln!(
                io::stderr().lock(),
                "Impossibile scrivere l'output: {error}"
            );
            ExitCode::FAILURE
        }
    }
}
