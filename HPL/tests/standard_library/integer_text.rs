use language_compiler::diagnostics::IntegerTextError;
use language_compiler::integer_kind::IntegerKind;
use language_compiler::standard_library::parse_integer_text;

// ====== test_integer_text_round_trips_every_i16_value ====== //
#[test]
fn test_integer_text_round_trips_every_i16_value() {
    for integer in i16::MIN..=i16::MAX {
        let text = integer.to_string();
        let expected = Ok(i128::from(integer));
        assert_eq!(parse_integer_text(&text, IntegerKind::I16), expected);
        assert_eq!(parse_integer_text(&text, IntegerKind::I64), expected);
    }
}

// ====== test_integer_text_accepts_signs_zeroes_and_i64_boundaries ====== //
#[test]
fn test_integer_text_accepts_signs_zeroes_and_i64_boundaries() {
    for (text, integer) in [
        ("+0", 0),
        ("-0", 0),
        ("00042", 42),
        ("-00042", -42),
        ("+00042", 42),
        ("9223372036854775807", i128::from(i64::MAX)),
        ("-9223372036854775808", i128::from(i64::MIN)),
    ] {
        assert_eq!(parse_integer_text(text, IntegerKind::I64), Ok(integer));
    }
}

// ====== test_integer_text_accepts_unsigned_boundaries ====== //
#[test]
fn test_integer_text_accepts_unsigned_boundaries() {
    for (text, kind, integer) in [
        ("255", IntegerKind::U8, i128::from(u8::MAX)),
        ("4294967295", IntegerKind::U32, i128::from(u32::MAX)),
        (
            "18446744073709551615",
            IntegerKind::U64,
            i128::from(u64::MAX),
        ),
        ("-0", IntegerKind::U8, 0),
        ("2147483647", IntegerKind::I32, i128::from(i32::MAX)),
        ("-2147483648", IntegerKind::I32, i128::from(i32::MIN)),
    ] {
        assert_eq!(parse_integer_text(text, kind), Ok(integer), "{text}");
    }
}

// ====== test_integer_text_rejects_non_decimal_formats ====== //
#[test]
fn test_integer_text_rejects_non_decimal_formats() {
    for text in [
        "", "+", "-", " 1", "1 ", "1\n", "1\r", "\t1", "1_000", "0x10", "0b10", "1.0", "1e3",
        "--1", "+-1", "1+", "１２", "١٢", "−1", "\0", "1\0",
    ] {
        for kind in [IntegerKind::I16, IntegerKind::I64, IntegerKind::U8] {
            assert_eq!(
                parse_integer_text(text, kind),
                Err(IntegerTextError::InvalidFormat),
                "{text:?}"
            );
        }
    }
}

// ====== test_integer_text_reports_range_errors ====== //
#[test]
fn test_integer_text_reports_range_errors() {
    for text in [
        "32768",
        "-32769",
        "9223372036854775807",
        "-9223372036854775808",
    ] {
        assert_eq!(
            parse_integer_text(text, IntegerKind::I16),
            Err(IntegerTextError::OutOfRange)
        );
    }
    for text in ["9223372036854775808", "-9223372036854775809"] {
        assert_eq!(
            parse_integer_text(text, IntegerKind::I64),
            Err(IntegerTextError::OutOfRange)
        );
    }
}

// ====== test_integer_text_reports_unsigned_range_errors ====== //
#[test]
fn test_integer_text_reports_unsigned_range_errors() {
    for (text, kind) in [
        ("256", IntegerKind::U8),
        ("-1", IntegerKind::U8),
        ("4294967296", IntegerKind::U32),
        ("18446744073709551616", IntegerKind::U64),
        ("-1", IntegerKind::U64),
        ("2147483648", IntegerKind::I32),
    ] {
        assert_eq!(
            parse_integer_text(text, kind),
            Err(IntegerTextError::OutOfRange),
            "{text}"
        );
    }
}

// ====== test_integer_text_validates_all_characters_before_range ====== //
#[test]
fn test_integer_text_validates_all_characters_before_range() {
    let text = format!("{}x", "9".repeat(100000));
    for kind in [IntegerKind::I16, IntegerKind::I64, IntegerKind::U64] {
        assert_eq!(
            parse_integer_text(&text, kind),
            Err(IntegerTextError::InvalidFormat)
        );
    }
}

// ====== test_integer_text_accepts_long_leading_zeroes ====== //
#[test]
fn test_integer_text_accepts_long_leading_zeroes() {
    let text = format!("-{}42", "0".repeat(100000));
    assert_eq!(parse_integer_text(&text, IntegerKind::I16), Ok(-42));
}
