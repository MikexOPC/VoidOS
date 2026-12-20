#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RuntimeError {
    MissingMain,
    Unsupported,
    Overflow,
    DivisionByZero,
    StepLimit,
    CallLimit,
    ResourceLimit,
    UninitializedVariable,
    InvalidExitCode,
    BufferIndex,
    BufferSize,
    ArrayIndex,
    ArrayLimit,
}

const DESCRIPTIONS: &[(&str, &str, &str)] = &[
    (
        "E0401",
        "Run richiede un punto di ingresso int main().",
        "Aggiungi un solo int main() al programma.",
    ),
    (
        "E0402",
        "Il programma usa una funzionalità non ancora eseguibile.",
        "Usa bool, tipi interi e string con funzioni, cicli, print e getline.",
    ),
    (
        "E0403",
        "Il risultato intero supera l'intervallo del tipo.",
        "Riduci il valore o usa esplicitamente un tipo più ampio.",
    ),
    (
        "E0404",
        "Divisione per zero durante l'esecuzione.",
        "Controlla che il divisore sia diverso da zero.",
    ),
    (
        "E0405",
        "Limite delle azioni di esecuzione superato.",
        "Controlla i cicli o aumenta il limite di esecuzione.",
    ),
    (
        "E0406",
        "Limite delle chiamate attive superato.",
        "Controlla la ricorsione o aumenta il limite delle chiamate.",
    ),
    (
        "E0407",
        "Limite delle risorse di esecuzione superato.",
        "Riduci output o valori attivi, oppure aumenta i limiti.",
    ),
    (
        "E0408",
        "La variabile non è ancora inizializzata nel percorso eseguito.",
        "Inizializza il globale prima di chiamare funzioni che lo leggono.",
    ),
    (
        "E0409",
        "Il valore restituito da main non è un codice di uscita valido.",
        "Restituisci da main un valore da 0 a 255.",
    ),
    (
        "E1006",
        "L'indice del buffer è fuori dai limiti.",
        "Usa un indice da 0 a buffer_len(&nome) meno uno.",
    ),
    (
        "E1007",
        "La dimensione del buffer è negativa o supera il limite.",
        "Usa una dimensione da 0 al limite maximum_buffer_bytes.",
    ),
    (
        "E1206",
        "L'indice dell'array è fuori dai limiti.",
        "Usa un indice da 0 alla lunghezza dell'array meno uno.",
    ),
    (
        "E1207",
        "Limite degli elementi array vivi superato.",
        "Riduci il numero o la dimensione degli array oppure aumenta maximum_array_elements.",
    ),
];

impl RuntimeError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> (&'static str, &'static str, &'static str) {
        DESCRIPTIONS[self as usize]
    }
}
