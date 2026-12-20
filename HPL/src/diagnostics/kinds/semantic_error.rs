#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SemanticError {
    DuplicateMain,
    BreakOutsideLoop,
    ContinueOutsideLoop,
    UnknownVariable,
    DuplicateVariable,
    ModifyConstant,
    NonBooleanCondition,
    NonBooleanOperand,
    ValueInVoidReturn,
    MissingReturnValue,
    MissingReturnPath,
    DuplicateFunction,
    UnknownFunction,
    ArgumentCount,
    TypeMismatch,
    OperatorTypes,
    IntegerLiteralRange,
    VoidValue,
    ReservedConversionName,
    ReservedTextParserName,
    InputDestination,
    InputDestinationType,
    MutableAccessContext,
    ReservedBufferName,
    ReferenceConflict,
    ReferenceAsValue,
    GlobalBuffer,
    ReferenceToUnownedType,
    ReferenceArgumentMismatch,
    RecursiveStruct,
    StructNameOrFieldDuplicate,
    UnknownField,
    MoveOutOfField,
    UnknownType,
    GlobalOwnedStruct,
    StructNestingLimit,
    ArrayLengthOutOfRange,
    UnsupportedArrayElement,
    ArrayLiteralLengthMismatch,
    IndexNonArray,
    ArrayIndexType,
}

const DESCRIPTIONS: &[(&str, &str, &str)] = &[
    (
        "E0201",
        "Il programma dichiara più di un int main.",
        "Mantieni un solo punto di ingresso int main.",
    ),
    (
        "E0202",
        "break è usato fuori da un ciclo.",
        "Usa break soltanto dentro while o for.",
    ),
    (
        "E0203",
        "continue è usato fuori da un ciclo.",
        "Usa continue soltanto dentro while o for.",
    ),
    (
        "E0204",
        "Variabile non definita nello scope corrente.",
        "Dichiara la variabile prima di usarla.",
    ),
    (
        "E0205",
        "Nome di variabile già dichiarato nello stesso scope.",
        "Usa un altro nome o un blocco distinto.",
    ),
    (
        "E0206",
        "Una variabile const non può essere modificata.",
        "Rimuovi la modifica o dichiara una variabile modificabile.",
    ),
    (
        "E0207",
        "La condizione deve avere tipo bool.",
        "Usa un valore bool o un confronto nella condizione.",
    ),
    (
        "E0208",
        "L'operando di && o || deve avere tipo bool.",
        "Usa un valore bool o un confronto come operando.",
    ),
    (
        "E0209",
        "Una funzione void non può restituire un valore.",
        "Usa return; oppure dichiara un tipo di risultato per la funzione.",
    ),
    (
        "E0210",
        "Il return di una funzione con risultato richiede un valore.",
        "Aggiungi un'espressione dopo return oppure dichiara la funzione void.",
    ),
    (
        "E0211",
        "Un percorso della funzione con risultato può raggiungere la fine senza return.",
        "Aggiungi un return con valore nei percorsi che raggiungono la fine del corpo.",
    ),
    (
        "E0212",
        "Nome di funzione già definito nello stesso file.",
        "Usa un nome diverso per ogni funzione ordinaria.",
    ),
    (
        "E0213",
        "La funzione chiamata non è definita nel file.",
        "Controlla il nome o definisci la funzione nel file.",
    ),
    (
        "E0214",
        "Il numero di argomenti non coincide con i parametri della funzione.",
        "Passa un argomento per ogni parametro dichiarato.",
    ),
    (
        "E0215",
        "Il valore non ha il tipo richiesto dalla dichiarazione.",
        "Usa un valore del tipo dichiarato o una conversione esplicita.",
    ),
    (
        "E0216",
        "I tipi degli operandi non sono compatibili con l'operatore.",
        "Usa operandi dei tipi richiesti e interi dello stesso tipo.",
    ),
    (
        "E0217",
        "Il letterale intero non rientra nel tipo richiesto.",
        "Usa un valore rappresentabile o un contesto intero più ampio.",
    ),
    (
        "E0218",
        "Una chiamata void non produce un valore.",
        "Usa la chiamata come istruzione oppure dichiara un risultato.",
    ),
    (
        "E0219",
        "Il nome della funzione è riservato a una conversione intera.",
        "Scegli un nome diverso da int, u8, i16, i32, u32, i64 e u64 per la funzione.",
    ),
    (
        "E0220",
        "Il nome della funzione è riservato alla lettura di interi da testo.",
        "Scegli un nome diverso da parse_int e da parse_ seguito da un tipo intero per la funzione.",
    ),
];

const RECURSIVE_STRUCT: (&str, &str, &str) = (
    "E1101",
    "La struct contiene sé stessa, direttamente o tramite altre struct.",
    "Rimuovi il campo ricorsivo: una struct ha dimensione finita.",
);
const STRUCT_NAME_OR_FIELD_DUPLICATE: (&str, &str, &str) = (
    "E1102",
    "Nome di struct o di campo già usato.",
    "Usa un nome diverso per ogni struct, funzione e campo della stessa struct.",
);
const UNKNOWN_FIELD: (&str, &str, &str) = (
    "E1103",
    "Il tipo non ha il campo indicato.",
    "Controlla il nome del campo nella dichiarazione della struct.",
);
const MOVE_OUT_OF_FIELD: (&str, &str, &str) = (
    "E1104",
    "Un campo non copiabile non si può leggere per valore.",
    "Presta il campo con &nome.campo o &let nome.campo in una chiamata.",
);
const UNKNOWN_TYPE: (&str, &str, &str) = (
    "E1105",
    "Tipo sconosciuto.",
    "Usa un tipo primitivo oppure dichiara una struct con questo nome.",
);
const STRUCT_NESTING_LIMIT: (&str, &str, &str) = (
    "E1107",
    "Le struct sono annidate in profondità eccessiva (massimo 32 livelli).",
    "Riduci l'annidamento: raggruppa i campi in meno livelli di struct.",
);
const GLOBAL_OWNED_STRUCT: (&str, &str, &str) = (
    "E1106",
    "Una struct non copiabile non può essere una variabile globale.",
    "Dichiara la variabile dentro una funzione e passala con & o &let.",
);
const ARRAY_LENGTH_OUT_OF_RANGE: (&str, &str, &str) = (
    "E1201",
    "La lunghezza dell'array deve essere compresa tra 1 e 1024.",
    "Usa una lunghezza intera positiva fino a 1024.",
);
const UNSUPPORTED_ARRAY_ELEMENT: (&str, &str, &str) = (
    "E1202",
    "Tipo di elemento non ammesso in un array.",
    "Usa un tipo copiabile (bool, intero, string o struct copiabile), senza array annidati.",
);
const ARRAY_LITERAL_LENGTH_MISMATCH: (&str, &str, &str) = (
    "E1203",
    "Il numero di elementi non coincide con la lunghezza dell'array.",
    "Fornisci esattamente gli elementi dichiarati oppure usa [valore; N].",
);
const INDEX_NON_ARRAY: (&str, &str, &str) = (
    "E1204",
    "L'indicizzazione con [...] richiede un array.",
    "Usa [...] solo su una variabile o un campo di tipo array.",
);
const ARRAY_INDEX_TYPE: (&str, &str, &str) = (
    "E1205",
    "L'indice dell'array deve avere tipo int (i32).",
    "Usa un'espressione di tipo int (i32) tra le parentesi quadre.",
);
const RESERVED_BUFFER_NAME: (&str, &str, &str) = (
    "E0225",
    "Il nome della funzione è riservato alle operazioni sui buffer.",
    "Scegli un nome diverso da buffer_new, buffer_len, buffer_get, buffer_set e buffer_copy.",
);
const REFERENCE_CONFLICT: (&str, &str, &str) = (
    "E1002",
    "L'argomento usa una variabile già passata con &let nella stessa chiamata.",
    "Passa la variabile una sola volta oppure usa solo riferimenti & di lettura.",
);
const REFERENCE_AS_VALUE: (&str, &str, &str) = (
    "E1004",
    "Un riferimento non può essere usato come valore.",
    "Passa il riferimento direttamente a un parametro riferimento, senza salvarlo né restituirlo.",
);
const GLOBAL_BUFFER: (&str, &str, &str) = (
    "E1005",
    "Un buffer non può essere una variabile globale.",
    "Dichiara il buffer dentro una funzione e passalo con & o &let.",
);
const REFERENCE_TO_UNOWNED_TYPE: (&str, &str, &str) = (
    "E1008",
    "Un parametro riferimento richiede un tipo posseduto.",
    "Usa un parametro per valore: solo buffer e struct ammettono & e &let.",
);
const REFERENCE_ARGUMENT_MISMATCH: (&str, &str, &str) = (
    "E1009",
    "L'argomento non corrisponde all'accesso del parametro.",
    "Usa &nome per un parametro &tipo e &let nome per un parametro &let tipo.",
);

impl SemanticError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> (&'static str, &'static str, &'static str) {
        match self {
            Self::InputDestination | Self::InputDestinationType | Self::MutableAccessContext => {
                typed_input::describe_input_error(self)
            }
            Self::ReservedBufferName => RESERVED_BUFFER_NAME,
            Self::RecursiveStruct => RECURSIVE_STRUCT,
            Self::StructNameOrFieldDuplicate => STRUCT_NAME_OR_FIELD_DUPLICATE,
            Self::UnknownField => UNKNOWN_FIELD,
            Self::MoveOutOfField => MOVE_OUT_OF_FIELD,
            Self::UnknownType => UNKNOWN_TYPE,
            Self::GlobalOwnedStruct => GLOBAL_OWNED_STRUCT,
            Self::StructNestingLimit => STRUCT_NESTING_LIMIT,
            Self::ArrayLengthOutOfRange => ARRAY_LENGTH_OUT_OF_RANGE,
            Self::UnsupportedArrayElement => UNSUPPORTED_ARRAY_ELEMENT,
            Self::ArrayLiteralLengthMismatch => ARRAY_LITERAL_LENGTH_MISMATCH,
            Self::IndexNonArray => INDEX_NON_ARRAY,
            Self::ArrayIndexType => ARRAY_INDEX_TYPE,
            Self::ReferenceConflict => REFERENCE_CONFLICT,
            Self::ReferenceAsValue => REFERENCE_AS_VALUE,
            Self::GlobalBuffer => GLOBAL_BUFFER,
            Self::ReferenceToUnownedType => REFERENCE_TO_UNOWNED_TYPE,
            Self::ReferenceArgumentMismatch => REFERENCE_ARGUMENT_MISMATCH,
            _ => DESCRIPTIONS[self as usize],
        }
    }
}
mod typed_input;
