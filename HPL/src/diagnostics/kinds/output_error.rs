#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum OutputError {
    InvalidEscape,
    InvalidFormat,
    ArgumentCount,
    ArgumentType,
    LiteralFormat,
}

const DESCRIPTIONS: &[(&str, &str, &str)] = &[
    (
        "E0301",
        "Escape non riconosciuto nel testo letterale.",
        "Usa soltanto \\n, \\\" o \\\\.",
    ),
    (
        "E0302",
        "Segnaposto non riconosciuto nel formato di print.",
        "Usa %d, %s oppure %% nel formato.",
    ),
    (
        "E0303",
        "Il numero di argomenti di print non coincide con il formato.",
        "Passa un valore per ogni %d o %s.",
    ),
    (
        "E0304",
        "L'argomento di print non è compatibile con il segnaposto.",
        "Usa un intero per %d e un valore string per %s.",
    ),
    (
        "E0305",
        "Print richiede una stringa di formato letterale.",
        "Inserisci un testo tra doppi apici come primo argomento.",
    ),
];

impl OutputError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> (&'static str, &'static str, &'static str) {
        DESCRIPTIONS[self as usize]
    }
}
