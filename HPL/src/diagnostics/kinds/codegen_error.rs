#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CodegenError {
    Unsupported,
    MissingMain,
    ToolchainFailed,
}

const DESCRIPTIONS: &[(&str, &str, &str)] = &[
    (
        "E1301",
        "Il backend LLVM non supporta ancora questo costrutto.",
        "Usa bool, interi, stringhe letterali, funzioni, cicli e print nella prima fase di build.",
    ),
    (
        "E1302",
        "Build richiede un punto di ingresso int main().",
        "Aggiungi un solo int main() al programma.",
    ),
    (
        "E1303",
        "Compilazione nativa tramite LLVM/clang non riuscita.",
        "Verifica che clang sia installato nel PATH o in C:\\msys64\\ucrt64\\bin\\clang.exe.",
    ),
];

impl CodegenError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> (&'static str, &'static str, &'static str) {
        DESCRIPTIONS[self as usize]
    }
}
