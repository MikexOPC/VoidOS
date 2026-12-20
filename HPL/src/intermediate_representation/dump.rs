use super::IntermediateProgram;
use std::io::{self, Write};

const DUMP_HEADER: &str = "HPL typed IR (experimental)";

// ====== write_intermediate_program ====== //
pub fn write_intermediate_program(
    program: &IntermediateProgram,
    output: &mut impl Write,
) -> io::Result<()> {
    writeln!(output, "{DUMP_HEADER}")?;
    for (identifier, binding) in program.bindings.iter().enumerate() {
        writeln!(output, "b{identifier} = {binding:?}")?;
    }
    for (identifier, definition) in program.structs.iter().enumerate() {
        writeln!(output, "t{identifier} = {definition:?}")?;
    }
    for (identifier, function) in program.functions.iter().enumerate() {
        writeln!(output, "f{identifier} = {function:?}")?;
    }
    for (identifier, expression) in program.expressions.iter().enumerate() {
        writeln!(output, "e{identifier} = {expression:?}")?;
    }
    for (identifier, instruction) in program.instructions.iter().enumerate() {
        writeln!(output, "s{identifier} = {instruction:?}")?;
    }
    writeln!(output, "globals = {:?}", program.global_variables)
}
