use super::super::super::{assert_program_output, execute_program};
use super::KIND_BOUNDARIES;
use language_compiler::parser::ParseLimits;
use language_compiler::runtime::{RuntimeLimits, StreamChannel, execute_source_with_io};
use std::io::{Cursor, sink};

// ====== test_text_parsers_exist_for_every_integer_kind ====== //
#[test]
fn test_text_parsers_exist_for_every_integer_kind() {
    for &(kind, minimum, maximum) in KIND_BOUNDARIES {
        let source = format!(
            "int main() {{ print(\"%d %d\", parse_{kind}(\"{minimum}\"), parse_{kind}(\"{maximum}\")); }}"
        );
        assert_program_output(&source, &format!("{minimum} {maximum}"));
    }
    for (call, code) in [
        ("parse_u8(\"256\")", "E0602"),
        ("parse_u8(\"-1\")", "E0602"),
        ("parse_u32(\"4294967296\")", "E0602"),
        ("parse_u64(\"18446744073709551616\")", "E0602"),
        ("parse_i32(\"abc\")", "E0601"),
    ] {
        let report = execute_program(&format!("int main() {{ {call}; }}"));
        assert_eq!(
            report.diagnostics[0].kind.describe_error().0,
            code,
            "{call}"
        );
    }
}

// ====== test_getline_reads_into_every_integer_kind ====== //
#[test]
fn test_getline_reads_into_every_integer_kind() {
    for (kind, text, expected) in [
        ("u8", "200", "ok 200"),
        ("u8", "300", "E0602"),
        ("u32", "4294967295", "ok 4294967295"),
        ("u64", "18446744073709551615", "ok 18446744073709551615"),
        ("i32", "-2147483648", "ok -2147483648"),
        ("u64", "-1", "E0602"),
    ] {
        let source = format!(
            "int main() {{ int numero: {kind} = 0; getline(&let numero); print(\"ok %d\", numero); }}"
        );
        let mut input = Cursor::new(format!("{text}\n").into_bytes());
        let report = execute_source_with_io(
            &source,
            ParseLimits::default(),
            RuntimeLimits::default(),
            &mut StreamChannel {
                input: &mut input,
                output: &mut sink(),
            },
        );
        let observed = report
            .diagnostics
            .first()
            .map_or(report.output.clone(), |error| {
                error.kind.describe_error().0.to_owned()
            });
        assert_eq!(observed, expected, "{kind} {text}");
    }
}
