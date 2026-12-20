use super::super::assert_program_output;
use super::assert_static_error;

// ====== test_conversion_literals_reject_out_of_range_magnitudes ====== //
#[test]
fn test_conversion_literals_reject_out_of_range_magnitudes() {
    for expression in [
        "i16(32768)",
        "i16(-32769)",
        "i64(9223372036854775808)",
        "i64(-9223372036854775809)",
    ] {
        assert_static_error(&format!("int main() {{ {expression}; }}"), "E0217");
    }
}

// ====== test_long_flat_conversion_expression_uses_bounded_host_stack ====== //
#[test]
fn test_long_flat_conversion_expression_uses_bounded_host_stack() {
    let expression = std::iter::repeat_n("i64(1)", 10000)
        .collect::<Vec<_>>()
        .join("+\n");
    let source = format!("int main() {{ print(\"%d\", {expression}); }}");
    assert_program_output(&source, "10000");
}

// ====== test_nested_conversions_obey_parser_depth_limit ====== //
#[test]
fn test_nested_conversions_obey_parser_depth_limit() {
    let source = format!(
        "int main() {{ {}1{}; }}",
        "i64(".repeat(200),
        ")".repeat(200)
    );
    assert_static_error(&source, "E0113");
}
