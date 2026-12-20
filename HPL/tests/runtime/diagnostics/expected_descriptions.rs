use language_compiler::diagnostics::{OutputError, RuntimeError};

type ErrorDescription = (&'static str, &'static str, &'static str);

pub(super) const OUTPUT_DESCRIPTIONS: &[(OutputError, ErrorDescription)] = &[
    (
        OutputError::InvalidEscape,
        (
            "E0301",
            "Escape non riconosciuto nel testo letterale.",
            "Usa soltanto \\n, \\\" o \\\\.",
        ),
    ),
    (
        OutputError::InvalidFormat,
        (
            "E0302",
            "Segnaposto non riconosciuto nel formato di print.",
            "Usa %d, %s oppure %% nel formato.",
        ),
    ),
    (
        OutputError::ArgumentCount,
        (
            "E0303",
            "Il numero di argomenti di print non coincide con il formato.",
            "Passa un valore per ogni %d o %s.",
        ),
    ),
    (
        OutputError::ArgumentType,
        (
            "E0304",
            "L'argomento di print non è compatibile con il segnaposto.",
            "Usa un intero per %d e un valore string per %s.",
        ),
    ),
    (
        OutputError::LiteralFormat,
        (
            "E0305",
            "Print richiede una stringa di formato letterale.",
            "Inserisci un testo tra doppi apici come primo argomento.",
        ),
    ),
];

pub(super) const RUNTIME_DESCRIPTIONS: &[(RuntimeError, ErrorDescription)] = &[
    (
        RuntimeError::MissingMain,
        (
            "E0401",
            "Run richiede un punto di ingresso int main().",
            "Aggiungi un solo int main() al programma.",
        ),
    ),
    (
        RuntimeError::Unsupported,
        (
            "E0402",
            "Il programma usa una funzionalità non ancora eseguibile.",
            "Usa bool, tipi interi e string con funzioni, cicli, print e getline.",
        ),
    ),
    (
        RuntimeError::Overflow,
        (
            "E0403",
            "Il risultato intero supera l'intervallo del tipo.",
            "Riduci il valore o usa esplicitamente un tipo più ampio.",
        ),
    ),
    (
        RuntimeError::DivisionByZero,
        (
            "E0404",
            "Divisione per zero durante l'esecuzione.",
            "Controlla che il divisore sia diverso da zero.",
        ),
    ),
    (
        RuntimeError::StepLimit,
        (
            "E0405",
            "Limite delle azioni di esecuzione superato.",
            "Controlla i cicli o aumenta il limite di esecuzione.",
        ),
    ),
    (
        RuntimeError::CallLimit,
        (
            "E0406",
            "Limite delle chiamate attive superato.",
            "Controlla la ricorsione o aumenta il limite delle chiamate.",
        ),
    ),
    (
        RuntimeError::ResourceLimit,
        (
            "E0407",
            "Limite delle risorse di esecuzione superato.",
            "Riduci output o valori attivi, oppure aumenta i limiti.",
        ),
    ),
    (
        RuntimeError::UninitializedVariable,
        (
            "E0408",
            "La variabile non è ancora inizializzata nel percorso eseguito.",
            "Inizializza il globale prima di chiamare funzioni che lo leggono.",
        ),
    ),
    (
        RuntimeError::InvalidExitCode,
        (
            "E0409",
            "Il valore restituito da main non è un codice di uscita valido.",
            "Restituisci da main un valore da 0 a 255.",
        ),
    ),
];
