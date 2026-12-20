use language_compiler::diagnostics::InputError;

type ErrorDescription = (&'static str, &'static str, &'static str);
const DESCRIPTIONS: &[(InputError, ErrorDescription)] = &[
    (
        InputError::EndOfInput,
        (
            "E0501",
            "Fine dell'input prima di leggere una riga.",
            "Fornisci una riga prima della fine dell'input.",
        ),
    ),
    (
        InputError::InvalidEncoding,
        (
            "E0502",
            "La riga letta non è UTF-8 valida.",
            "Fornisci testo con codifica UTF-8.",
        ),
    ),
    (
        InputError::ReadFailure,
        (
            "E0503",
            "Impossibile leggere dallo standard input.",
            "Controlla che il canale di input sia disponibile.",
        ),
    ),
    (
        InputError::LineLimit,
        (
            "E0504",
            "Limite di lunghezza della riga di input superato.",
            "Riduci la riga o aumenta il limite di input.",
        ),
    ),
    (
        InputError::WriteFailure,
        (
            "E0505",
            "Impossibile scrivere sul canale di output.",
            "Controlla che il canale di output sia disponibile.",
        ),
    ),
];

// ====== test_input_diagnostics_match_exact_messages ====== //
#[test]
fn test_input_diagnostics_match_exact_messages() {
    for &(error, expected) in DESCRIPTIONS {
        assert_eq!(error.describe_error(), expected);
    }
}
