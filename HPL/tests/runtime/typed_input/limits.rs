use super::{assert_input_output, execute_input};
use language_compiler::runtime::RuntimeLimits;

// ====== test_typed_input_keeps_old_and_new_text_within_live_quota ====== //
#[test]
fn test_typed_input_keeps_old_and_new_text_within_live_quota() {
    let source = "int main() { string nome = \"abcd\"; getline(&let nome); }";
    for (maximum, expected) in [(7, Some("E0407")), (8, None)] {
        let limits = RuntimeLimits {
            maximum_text_bytes: maximum,
            ..RuntimeLimits::default()
        };
        let report = execute_input(source, b"wxyz\n", limits);
        assert_eq!(
            report
                .diagnostics
                .first()
                .map(|error| error.kind.describe_error().0),
            expected
        );
    }
}

// ====== test_typed_input_releases_old_text_after_successful_replacement ====== //
#[test]
fn test_typed_input_releases_old_text_after_successful_replacement() {
    let source = r#"int main() { string nome = "abcd"; getline(&let nome); getline(&let nome); print("%s", nome); }"#;
    let limits = RuntimeLimits {
        maximum_text_bytes: 8,
        ..RuntimeLimits::default()
    };
    let report = execute_input(source, b"efgh\nijkl\n", limits);
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert_eq!(report.output, "ijkl");
}

// ====== test_typed_input_numeric_temporary_counts_toward_text_quota ====== //
#[test]
fn test_typed_input_numeric_temporary_counts_toward_text_quota() {
    let source = "int main() { int numero = 0; getline(&let numero); getline(&let numero); }";
    for maximum in [1, 2] {
        let limits = RuntimeLimits {
            maximum_text_bytes: maximum,
            ..RuntimeLimits::default()
        };
        let report = execute_input(source, b"42\n42\n", limits);
        if maximum == 1 {
            assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
        } else {
            assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
        }
    }
}

// ====== test_typed_input_still_enforces_steps_and_tasks ====== //
#[test]
fn test_typed_input_still_enforces_steps_and_tasks() {
    let source = "int main() { int numero = 0; while (true) { getline(&let numero); } }";
    let limits = RuntimeLimits {
        maximum_steps: 30,
        ..RuntimeLimits::default()
    };
    let report = execute_input(source, &b"1\n".repeat(100), limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0405");
    let limits = RuntimeLimits {
        maximum_tasks: 1,
        ..RuntimeLimits::default()
    };
    let report = execute_input(source, b"1\n", limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
}

// ====== test_typed_input_does_not_consume_values_from_enclosing_expression ====== //
#[test]
fn test_typed_input_does_not_consume_values_from_enclosing_expression() {
    let source = r#"int numero = 0; function leggi(): int { getline(&let numero); return numero; }
        int main() { print("%d %d", 7 + leggi(), numero); }"#;
    assert_input_output(source, b"12\n", "19 12");
}
