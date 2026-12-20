#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum InputError {
    EndOfInput,
    InvalidEncoding,
    ReadFailure,
    LineLimit,
    WriteFailure,
}

const DESCRIPTIONS: &[(&str, &str, &str)] = &[
    (
        "E0501",
        "Fine dell'input prima di leggere una riga.",
        "Fornisci una riga prima della fine dell'input.",
    ),
    (
        "E0502",
        "La riga letta non è UTF-8 valida.",
        "Fornisci testo con codifica UTF-8.",
    ),
    (
        "E0503",
        "Impossibile leggere dallo standard input.",
        "Controlla che il canale di input sia disponibile.",
    ),
    (
        "E0504",
        "Limite di lunghezza della riga di input superato.",
        "Riduci la riga o aumenta il limite di input.",
    ),
    (
        "E0505",
        "Impossibile scrivere sul canale di output.",
        "Controlla che il canale di output sia disponibile.",
    ),
];

impl InputError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> (&'static str, &'static str, &'static str) {
        DESCRIPTIONS[self as usize]
    }
}
