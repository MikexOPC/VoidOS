use super::expected_descriptions::{OUTPUT_DESCRIPTIONS, RUNTIME_DESCRIPTIONS};

// ====== test_output_error_messages_match_catalog ====== //
#[test]
fn test_output_error_messages_match_catalog() {
    for &(error, expected) in OUTPUT_DESCRIPTIONS {
        assert_eq!(error.describe_error(), expected);
    }
}

// ====== test_runtime_error_messages_match_catalog ====== //
#[test]
fn test_runtime_error_messages_match_catalog() {
    for &(error, expected) in RUNTIME_DESCRIPTIONS {
        assert_eq!(error.describe_error(), expected);
    }
}
