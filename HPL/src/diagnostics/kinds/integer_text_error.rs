#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum IntegerTextError {
    InvalidFormat,
    OutOfRange,
}

impl IntegerTextError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> (&'static str, &'static str, &'static str) {
        match self {
            Self::InvalidFormat => (
                "E0601",
                "Il testo non rappresenta un intero decimale valido.",
                "Usa un segno facoltativo seguito da cifre ASCII, senza spazi o separatori.",
            ),
            Self::OutOfRange => (
                "E0602",
                "L'intero letto dal testo supera l'intervallo del tipo richiesto.",
                "Riduci il valore oppure usa parse_i64 per ottenere un intero più ampio.",
            ),
        }
    }
}
