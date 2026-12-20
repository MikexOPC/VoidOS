#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LoweringError {
    Unsupported,
    NodeLimit,
}

impl LoweringError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> (&'static str, &'static str, &'static str) {
        match self {
            Self::Unsupported => (
                "E0701",
                "Il costrutto non è supportato dalla prima rappresentazione intermedia.",
                "Usa bool, tipi interi, string e le chiamate supportate dal nucleo HPL.",
            ),
            Self::NodeLimit => (
                "E0702",
                "Limite del numero di nodi della rappresentazione intermedia superato.",
                "Riduci il programma o aumenta il limite dei nodi intermedi.",
            ),
        }
    }
}
