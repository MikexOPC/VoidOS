use language_compiler::diagnostics::{ErrorKind, LoweringError};
use language_compiler::intermediate_representation::{LoweringLimits, lower_source};
use language_compiler::parser::ParseLimits;
use language_compiler::semantic_analysis::check_source;

// ====== test_ir_preserves_static_diagnostics_without_partial_program ====== //
#[test]
fn test_ir_preserves_static_diagnostics_without_partial_program() {
    for source in [
        "int main() { int numero = ; }",
        "int main() { assente++; }",
        "int main() { bool attivo = 1; }",
        "int main() { getline(&let assente); }",
    ] {
        let report = lower_source(source, ParseLimits::default(), LoweringLimits::default());
        assert!(report.program.is_none());
        assert_eq!(
            report.diagnostics,
            check_source(source, ParseLimits::default())
        );
    }
}

// ====== test_ir_rejects_unsupported_types_and_calls ====== //
#[test]
fn test_ir_rejects_unsupported_types_and_calls() {
    for source in [
        "int main() { int numero: i128 = 1; }",
        "function calcola(): u128 { return 1; } int main() {}",
        "function void leggi(int numero: i128) {} int main() {}",
        "int main() { bool(true); }",
        "int main() { main(); }",
        "function void print() {} int main() {}",
    ] {
        let report = lower_source(source, ParseLimits::default(), LoweringLimits::default());
        assert!(report.program.is_none(), "{source}");
        assert!(
            report
                .diagnostics
                .iter()
                .any(|error| error.kind.describe_error().0 == "E0701"),
            "{source}: {:?}",
            report.diagnostics
        );
    }
}

// ====== test_ir_limits_all_generated_nodes_at_exact_boundary ====== //
#[test]
fn test_ir_limits_all_generated_nodes_at_exact_boundary() {
    let source = "int main() { int numero = 1; }";
    for maximum_nodes in 0..=5 {
        let report = lower_source(
            source,
            ParseLimits::default(),
            LoweringLimits { maximum_nodes },
        );
        if maximum_nodes == 5 {
            assert!(report.diagnostics.is_empty());
            assert!(report.program.is_some());
        } else {
            assert!(report.program.is_none());
            assert_eq!(report.diagnostics.len(), 1);
            assert_eq!(
                report.diagnostics[0].kind,
                ErrorKind::Lowering(LoweringError::NodeLimit)
            );
        }
    }
}

// ====== test_ir_unsupported_diagnostic_preserves_position_and_error_cap ====== //
#[test]
fn test_ir_unsupported_diagnostic_preserves_position_and_error_cap() {
    let source = "int prima: i128 = 1;\nint seconda: u128 = 2; int main() {}";
    let limits = ParseLimits {
        maximum_errors: 1,
        ..ParseLimits::default()
    };
    let report = lower_source(source, limits, LoweringLimits::default());
    assert_eq!(report.diagnostics.len(), 1);
    let span = report.diagnostics[0].span;
    assert_eq!(span.start.line_number, 1);
    assert_eq!(span.start.column_number, 1);
    assert_eq!(
        &source[span.start.byte_offset..span.end.byte_offset],
        "int prima: i128 = 1;"
    );
}

// ====== test_ir_error_messages_are_exact ====== //
#[test]
fn test_ir_error_messages_are_exact() {
    assert_eq!(
        LoweringError::Unsupported.describe_error(),
        (
            "E0701",
            "Il costrutto non è supportato dalla prima rappresentazione intermedia.",
            "Usa bool, tipi interi, string e le chiamate supportate dal nucleo HPL.",
        )
    );
    assert_eq!(
        LoweringError::NodeLimit.describe_error(),
        (
            "E0702",
            "Limite del numero di nodi della rappresentazione intermedia superato.",
            "Riduci il programma o aumenta il limite dei nodi intermedi.",
        )
    );
}

// ====== test_ir_does_not_execute_runtime_failures ====== //
#[test]
fn test_ir_does_not_execute_runtime_failures() {
    let source = "int main() { int numero = 0; getline(&let numero); parse_int(\"abc\"); int errore = 1 / 0; }";
    let report = lower_source(source, ParseLimits::default(), LoweringLimits::default());
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
    assert!(report.program.is_some());
}
