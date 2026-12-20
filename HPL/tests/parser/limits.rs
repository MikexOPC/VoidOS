use language_compiler::parser::{ParseLimits, parse_source};

// ====== test_parser_limits_nested_parentheses ====== //
#[test]
fn test_parser_limits_nested_parentheses() {
    let source = format!(
        "int main() {{ return {}1{}; }}",
        "(".repeat(1000),
        ")".repeat(1000)
    );
    let report = parse_source(&source, ParseLimits::default());
    assert_eq!(report.diagnostics.len(), 1);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0113");
    assert_eq!(
        report.diagnostics[0].kind.describe_error().1,
        "Limite di annidamento del parser superato."
    );
}

// ====== test_parser_limits_ast_nodes ====== //
#[test]
fn test_parser_limits_ast_nodes() {
    let limits = ParseLimits {
        maximum_nodes: 1,
        ..ParseLimits::default()
    };
    let report = parse_source("int main() { return 1 + 2; }", limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0114");
    assert_eq!(
        report.diagnostics[0].kind.describe_error().1,
        "Limite del numero di nodi superato."
    );
}

// ====== test_parser_limits_error_count ====== //
#[test]
fn test_parser_limits_error_count() {
    let limits = ParseLimits {
        maximum_errors: 2,
        ..ParseLimits::default()
    };
    let source = format!("int main() {{ {} }}", "int valore = ; ".repeat(100));
    assert_eq!(parse_source(&source, limits).diagnostics.len(), 2);
}

// ====== test_parser_handles_long_flat_expression_without_recursive_drop ====== //
#[test]
fn test_parser_handles_long_flat_expression_without_recursive_drop() {
    let source = format!("int main() {{ return 1{}; }}", " + 1\n".repeat(10000));
    let report = parse_source(&source, ParseLimits::default());
    assert!(report.diagnostics.is_empty());
    assert_eq!(report.program.expressions.len(), 20001);
}

// ====== test_parser_terminates_on_deterministic_generated_inputs ====== //
#[test]
fn test_parser_terminates_on_deterministic_generated_inputs() {
    let fragments = [
        "int ",
        "numero ",
        "= ",
        "1 ",
        "; ",
        "{ ",
        "} ",
        "( ",
        ") ",
        "function ",
        "return ",
        "if ",
    ];
    for seed in 0..256_usize {
        let source: String = (0..64)
            .map(|index| fragments[(seed + index * 7) % fragments.len()])
            .collect();
        let report = parse_source(&source, ParseLimits::default());
        assert!(report.diagnostics.len() <= 20);
        assert_eq!(report, parse_source(&source, ParseLimits::default()));
    }
}

// ====== test_parser_caps_requested_depth_to_safe_ceiling ====== //
#[test]
fn test_parser_caps_requested_depth_to_safe_ceiling() {
    let limits = ParseLimits {
        maximum_depth: usize::MAX,
        ..ParseLimits::default()
    };
    let source = format!(
        "int main() {{ {} {} }}",
        "if (true) {".repeat(1000),
        "}".repeat(1000)
    );
    let report = parse_source(&source, limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0113");
}

// ====== test_parser_limits_chained_else_if ====== //
#[test]
fn test_parser_limits_chained_else_if() {
    let source = format!(
        "int main() {{ if (true) {{}} {} }}",
        "else if (true) {}\n".repeat(1000)
    );
    let report = parse_source(&source, ParseLimits::default());
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0113");
}
