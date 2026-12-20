#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ErrorKind {
    Module(super::ModuleError),
    Codegen(super::CodegenError),
    Lowering(super::LoweringError),
    ControlFlow(super::ControlFlowError),
    IntegerText(super::IntegerTextError),
    Input(super::InputError),
    Semantic(super::SemanticError),
    Parser(super::ParserError),
    Output(super::OutputError),
    Runtime(super::RuntimeError),
    ReadFile,
    InvalidEncoding,
    UnknownCharacter,
    UnclosedComment,
    SourceLimit,
    LineLimit,
    TokenLimit,
    UnclosedString,
    NullCharacter,
    UiComponent,
    UiWindowDimension,
}

type ErrorDescription = (&'static str, &'static str, &'static str);
const READ_FILE: ErrorDescription = (
    "E0001",
    "Impossibile leggere il file sorgente.",
    "Controlla percorso e permessi del file.",
);
const INVALID_ENCODING: ErrorDescription = (
    "E0002",
    "Il sorgente non è UTF-8 valido.",
    "Salva il file con codifica UTF-8.",
);
const UNKNOWN_CHARACTER: ErrorDescription = (
    "E0003",
    "Carattere non riconosciuto dal lexer iniziale.",
    "Usa i simboli della grammatica lessicale.",
);
const UNCLOSED_COMMENT: ErrorDescription = (
    "E0004",
    "Commento di blocco non terminato.",
    "Aggiungi */ per chiudere il commento.",
);
const SOURCE_LIMIT: ErrorDescription = (
    "E0005",
    "Limite di dimensione del sorgente superato.",
    "Riduci il sorgente o aumenta il limite.",
);
const LINE_LIMIT: ErrorDescription = (
    "E0006",
    "Limite di lunghezza della riga superato.",
    "Dividi la riga o aumenta il limite.",
);
const TOKEN_LIMIT: ErrorDescription = (
    "E0007",
    "Limite del numero di token superato.",
    "Riduci il sorgente o aumenta il limite.",
);
const UNCLOSED_STRING: ErrorDescription = (
    "E0008",
    "Stringa non terminata sulla stessa riga.",
    "Chiudi la stringa prima della nuova riga.",
);
const NULL_CHARACTER: ErrorDescription = (
    "E0009",
    "Carattere nullo nel sorgente.",
    "Rimuovi il carattere nullo.",
);

impl ErrorKind {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> ErrorDescription {
        match self {
            Self::Module(error) => error.describe_error(),
            Self::Codegen(error) => error.describe_error(),
            Self::Lowering(error) => error.describe_error(),
            Self::ControlFlow(error) => error.describe_error(),
            Self::IntegerText(error) => error.describe_error(),
            Self::Input(error) => error.describe_error(),
            Self::Semantic(error) => error.describe_error(),
            Self::Parser(error) => error.describe_error(),
            Self::Output(error) => error.describe_error(),
            Self::Runtime(error) => error.describe_error(),
            Self::ReadFile => READ_FILE,
            Self::InvalidEncoding => INVALID_ENCODING,
            Self::UnknownCharacter => UNKNOWN_CHARACTER,
            Self::UnclosedComment => UNCLOSED_COMMENT,
            Self::SourceLimit => SOURCE_LIMIT,
            Self::LineLimit => LINE_LIMIT,
            Self::TokenLimit => TOKEN_LIMIT,
            Self::UnclosedString => UNCLOSED_STRING,
            Self::NullCharacter => NULL_CHARACTER,
            Self::UiComponent => (
                "E1402",
                "Componente UI non valido.",
                "Controlla definizione, nome, import e ricorsione del componente.",
            ),
            Self::UiWindowDimension => (
                "E1403",
                "Dimensioni della finestra non valide.",
                "Usa interi compresi tra 1 e 4096 per ciascun asse.",
            ),
        }
    }
}
