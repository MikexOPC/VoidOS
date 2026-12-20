use super::lower_program;
use language_compiler::intermediate_representation::{
    LoweringLimits, lower_source, write_intermediate_program,
};
use language_compiler::parser::ParseLimits;
use std::io::{self, Write};

// ====== test_ir_handles_long_flat_expression_without_host_recursion ====== //
#[test]
fn test_ir_handles_long_flat_expression_without_host_recursion() {
    let expression = vec!["1"; 10000].join(" +\n");
    let program = lower_program(&format!("int main() {{ int numero = {expression}; }}"));
    assert_eq!(program.expressions.len(), 19999);
    write_intermediate_program(&program, &mut io::sink()).unwrap();
}

// ====== test_ir_keeps_distinct_ids_for_many_declarations ====== //
#[test]
fn test_ir_keeps_distinct_ids_for_many_declarations() {
    let declarations: String = (0..5000)
        .map(|index| format!("int numero_{index} = 1;\n"))
        .collect();
    let program = lower_program(&format!("int main() {{\n{declarations}}}"));
    assert_eq!(program.bindings.len(), 5000);
    assert_eq!(program.expressions.len(), 5000);
}

// ====== test_ir_is_deterministic_for_mutated_sources ====== //
#[test]
fn test_ir_is_deterministic_for_mutated_sources() {
    for fragment in [
        "",
        "&let",
        "getline(&",
        "\0",
        "int numero: i128 = 1;",
        "while (true) { break; }",
        "int numero = 1 / 0;",
    ] {
        let source = format!("int main() {{ {fragment} }}");
        let first = lower_source(&source, ParseLimits::default(), LoweringLimits::default());
        assert_eq!(
            first,
            lower_source(&source, ParseLimits::default(), LoweringLimits::default())
        );
    }
}

// ====== test_ir_dump_is_deterministic_and_owns_decoded_values ====== //
#[test]
fn test_ir_dump_is_deterministic_and_owns_decoded_values() {
    let source = String::from("int main() { string nome = \"HPL\\n\"; }");
    let program = lower_program(&source);
    drop(source);
    let mut first = Vec::new();
    let mut second = Vec::new();
    write_intermediate_program(&program, &mut first).unwrap();
    write_intermediate_program(&program, &mut second).unwrap();
    assert_eq!(first, second);
    assert!(String::from_utf8(first).unwrap().contains("HPL\\n"));
}

struct FailingOutput;

impl Write for FailingOutput {
    // ====== write ====== //
    fn write(&mut self, _: &[u8]) -> io::Result<usize> {
        Err(io::Error::other("output non disponibile"))
    }

    // ====== flush ====== //
    fn flush(&mut self) -> io::Result<()> {
        Ok(())
    }
}

// ====== test_ir_dump_propagates_write_failures ====== //
#[test]
fn test_ir_dump_propagates_write_failures() {
    let program = lower_program("int main() {}");
    assert!(write_intermediate_program(&program, &mut FailingOutput).is_err());
}

// ====== test_ir_empty_library_respects_zero_node_limit ====== //
#[test]
fn test_ir_empty_library_respects_zero_node_limit() {
    let report = lower_source(
        "",
        ParseLimits::default(),
        LoweringLimits { maximum_nodes: 0 },
    );
    assert!(report.diagnostics.is_empty());
    let program = report.program.unwrap();
    assert!(program.functions.is_empty());
    assert!(program.instructions.is_empty());
}

// ====== test_ir_accepts_existing_complete_examples ====== //
#[test]
fn test_ir_accepts_existing_complete_examples() {
    for source in [
        include_str!("../../examples/runtime/first_program.hpl"),
        include_str!("../../examples/runtime/interactive_program.hpl"),
        include_str!("../../examples/runtime/conversions/integer_conversions.hpl"),
        include_str!("../../examples/runtime/numeric_input/age_program.hpl"),
        include_str!("../../examples/runtime/typed_input/double_program.hpl"),
    ] {
        lower_program(source);
    }
}
