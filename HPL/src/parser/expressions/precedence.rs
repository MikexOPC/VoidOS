const PRECEDENCES: &[(&str, u8)] = &[
    ("||", 1),
    ("&&", 2),
    ("==", 3),
    ("!=", 3),
    ("<", 4),
    (">", 4),
    ("<=", 4),
    (">=", 4),
    ("|", 5),
    ("^", 6),
    ("&", 7),
    ("<<", 8),
    (">>", 8),
    ("+", 9),
    ("-", 9),
    ("*", 10),
    ("/", 10),
    ("%", 10),
];

// ====== read_precedence ====== //
pub(super) fn read_precedence(operator: &str) -> Option<u8> {
    PRECEDENCES
        .iter()
        .find(|(name, _)| *name == operator)
        .map(|(_, precedence)| *precedence)
}
