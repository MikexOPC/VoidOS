use super::execute_input;
use language_compiler::runtime::RuntimeLimits;

// ====== test_getline_enforces_line_limit_including_terminator ====== //
#[test]
fn test_getline_enforces_line_limit_including_terminator() {
    let limits = RuntimeLimits {
        maximum_input_line_bytes: 4,
        ..RuntimeLimits::default()
    };
    for input in [b"Ada\n".as_slice(), b"Ada", b"\r\n"] {
        let report = execute_input("int main() { getline(); }", input, limits);
        assert!(report.diagnostics.is_empty());
    }
    for input in [b"Ada\r\n".as_slice(), b"ABCDE"] {
        let report = execute_input("int main() { getline(); }", input, limits);
        assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0504");
    }
}

// ====== test_getline_counts_utf8_bytes ====== //
#[test]
fn test_getline_counts_utf8_bytes() {
    let limits = RuntimeLimits {
        maximum_input_line_bytes: 2,
        ..RuntimeLimits::default()
    };
    let report = execute_input("int main() { getline(); }", "è\n".as_bytes(), limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0504");
}

// ====== test_zero_line_limit_rejects_even_an_empty_line ====== //
#[test]
fn test_zero_line_limit_rejects_even_an_empty_line() {
    let limits = RuntimeLimits {
        maximum_input_line_bytes: 0,
        ..RuntimeLimits::default()
    };
    let report = execute_input("int main() { getline(); }", b"\n", limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0504");
}

// ====== test_text_budget_counts_live_allocations ====== //
#[test]
fn test_text_budget_counts_live_allocations() {
    let limits = RuntimeLimits {
        maximum_text_bytes: 4,
        ..RuntimeLimits::default()
    };
    let source = r#"int main() { string primo = "abc"; string secondo = "de"; }"#;
    let report = execute_input(source, b"", limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
}

// ====== test_text_budget_releases_block_and_function_storage ====== //
#[test]
fn test_text_budget_releases_block_and_function_storage() {
    let limits = RuntimeLimits {
        maximum_text_bytes: 3,
        ..RuntimeLimits::default()
    };
    let source = r#"function crea(): string { string testo = "abc"; return testo; }
        int main() { for (int indice = 0; indice < 1000; indice++) { string testo = crea(); } }"#;
    let report = execute_input(source, b"", limits);
    assert!(report.diagnostics.is_empty(), "{:?}", report.diagnostics);
}

// ====== test_shared_string_copies_do_not_duplicate_storage ====== //
#[test]
fn test_shared_string_copies_do_not_duplicate_storage() {
    let limits = RuntimeLimits {
        maximum_text_bytes: 3,
        ..RuntimeLimits::default()
    };
    let source = r#"int main() { string originale = "abc"; string copia = originale; }"#;
    let report = execute_input(source, b"", limits);
    assert!(report.diagnostics.is_empty());
}

// ====== test_getline_obeys_remaining_text_budget ====== //
#[test]
fn test_getline_obeys_remaining_text_budget() {
    let limits = RuntimeLimits {
        maximum_text_bytes: 3,
        ..RuntimeLimits::default()
    };
    for input in [b"abc\n".as_slice(), b"abc\r\n", b"abc"] {
        assert!(
            execute_input("int main() { getline(); }", input, limits)
                .diagnostics
                .is_empty()
        );
    }
    for input in [b"abcd\n".as_slice(), b"abcdef\n"] {
        let report = execute_input("int main() { getline(); }", input, limits);
        assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
    }
}

// ====== test_zero_text_budget_accepts_only_empty_text ====== //
#[test]
fn test_zero_text_budget_accepts_only_empty_text() {
    let limits = RuntimeLimits {
        maximum_text_bytes: 0,
        ..RuntimeLimits::default()
    };
    assert!(
        execute_input("int main() { getline(); }", b"\n", limits)
            .diagnostics
            .is_empty()
    );
    let report = execute_input(r#"int main() { string nome = "a"; }"#, b"", limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
}

// ====== test_text_budget_uses_decoded_literal_size ====== //
#[test]
fn test_text_budget_uses_decoded_literal_size() {
    let limits = RuntimeLimits {
        maximum_text_bytes: 1,
        ..RuntimeLimits::default()
    };
    for literal in [r#""\n""#, r#""\\""#, r#""\"""#] {
        let source = format!("int main() {{ string testo = {literal}; }}");
        assert!(execute_input(&source, b"", limits).diagnostics.is_empty());
    }
    let report = execute_input(r#"int main() { string testo = "è"; }"#, b"", limits);
    assert_eq!(report.diagnostics[0].kind.describe_error().0, "E0407");
}
