type ErrorDescription = (&'static str, &'static str, &'static str);

const UNSUPPORTED: ErrorDescription = (
    "E0901",
    "Il costrutto non è ancora convertito nella rappresentazione a blocchi.",
    "Usa un programma intermedio con main di tipo intero.",
);
const LIMIT_EXCEEDED: ErrorDescription = (
    "E0902",
    "Limite della rappresentazione a blocchi superato.",
    "Riduci il programma o aumenta i limiti della rappresentazione a blocchi.",
);
const INVALID_REFERENCE: ErrorDescription = (
    "E0903",
    "Il riferimento a blocco, temporaneo, binding o funzione non è valido.",
    "Usa solo indici esistenti nella stessa funzione e nello stesso programma.",
);
const TYPE_MISMATCH: ErrorDescription = (
    "E0904",
    "I tipi dei temporanei o dei binding non sono compatibili con l'operazione.",
    "Usa operandi del tipo richiesto dall'operazione.",
);
const USE_BEFORE_DEFINITION: ErrorDescription = (
    "E0905",
    "Un temporaneo viene letto prima di essere definito su ogni percorso.",
    "Definisci il temporaneo in un passo che precede la lettura su ogni percorso.",
);
const UNAVAILABLE_BINDING: ErrorDescription = (
    "E0907",
    "Un binding viene usato quando non è disponibile su ogni percorso.",
    "Dichiara il binding prima dell'uso e non usarlo dopo la fine del suo scope.",
);
const DUPLICATE_DECLARATION: ErrorDescription = (
    "E0908",
    "Un binding viene dichiarato mentre è ancora disponibile.",
    "Chiudi lo scope del binding prima di dichiararlo di nuovo.",
);
const TEMPORARY_READ_TWICE: ErrorDescription = (
    "E0909",
    "Un temporaneo viene letto più di una volta.",
    "Ogni temporaneo si legge una sola volta: calcola di nuovo il valore o copialo.",
);
const USE_AFTER_MOVE: ErrorDescription = (
    "E1001",
    "Il valore è stato spostato e non è più disponibile.",
    "Usa buffer_copy(&nome) prima di spostarlo oppure assegna di nuovo la variabile con let.",
);
const SCOPE_MISMATCH: ErrorDescription = (
    "E0906",
    "Gli scope aperti non sono coerenti con i percorsi del grafo.",
    "Chiudi ogni scope aperto prima del ritorno e mantieni la stessa profondità nei punti di unione.",
);

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ControlFlowError {
    Unsupported,
    LimitExceeded,
    InvalidReference,
    TypeMismatch,
    UseBeforeDefinition,
    ScopeMismatch,
    UnavailableBinding,
    DuplicateDeclaration,
    TemporaryReadTwice,
    UseAfterMove,
}

impl ControlFlowError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> ErrorDescription {
        match self {
            Self::Unsupported => UNSUPPORTED,
            Self::LimitExceeded => LIMIT_EXCEEDED,
            Self::InvalidReference => INVALID_REFERENCE,
            Self::TypeMismatch => TYPE_MISMATCH,
            Self::UseBeforeDefinition => USE_BEFORE_DEFINITION,
            Self::ScopeMismatch => SCOPE_MISMATCH,
            Self::UnavailableBinding => UNAVAILABLE_BINDING,
            Self::DuplicateDeclaration => DUPLICATE_DECLARATION,
            Self::TemporaryReadTwice => TEMPORARY_READ_TWICE,
            Self::UseAfterMove => USE_AFTER_MOVE,
        }
    }
}
