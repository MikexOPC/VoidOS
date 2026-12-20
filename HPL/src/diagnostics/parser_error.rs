#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ParserError {
    Identifier,
    TypeName,
    Expression,
    Semicolon,
    OpeningParenthesis,
    ClosingParenthesis,
    OpeningBrace,
    ClosingBrace,
    Assignment,
    ReturnType,
    Declaration,
    Statement,
    DepthLimit,
    NodeLimit,
    MutableAccess,
    Reference,
    EmptyStruct,
    ClosingBracket,
    ArrayLength,
}

const DESCRIPTIONS: &[(&str, &str, &str)] = &[
    (
        "E0101",
        "Atteso un nome valido.",
        "Inserisci un identificatore non riservato.",
    ),
    (
        "E0102",
        "Atteso un nome di tipo.",
        "Indica il tipo dichiarato.",
    ),
    (
        "E0103",
        "Atteso un valore o un'espressione.",
        "Inserisci un valore, un nome o una chiamata.",
    ),
    (
        "E0104",
        "Manca il punto e virgola.",
        "Termina l'istruzione con ;.",
    ),
    (
        "E0105",
        "Manca la parentesi tonda di apertura.",
        "Inserisci (.",
    ),
    (
        "E0106",
        "Manca la parentesi tonda di chiusura.",
        "Inserisci ).",
    ),
    (
        "E0107",
        "Il blocco richiede una graffa di apertura.",
        "Racchiudi il corpo tra { e }.",
    ),
    (
        "E0108",
        "Il blocco non è chiuso.",
        "Aggiungi } per chiudere il blocco.",
    ),
    (
        "E0109",
        "Manca l'assegnazione del valore.",
        "Inserisci = e il valore iniziale.",
    ),
    (
        "E0110",
        "La funzione deve dichiarare il risultato.",
        "Usa function void nome oppure : tipo dopo i parametri.",
    ),
    (
        "E0111",
        "Attesa una dichiarazione di variabile o funzione.",
        "Dichiara main, function o una variabile inizializzata.",
    ),
    (
        "E0112",
        "Attesa una chiamata o un incremento come istruzione.",
        "Usa una chiamata, nome++ oppure let per riassegnare.",
    ),
    (
        "E0113",
        "Limite di annidamento del parser superato.",
        "Riduci l'annidamento del programma.",
    ),
    (
        "E0114",
        "Limite del numero di nodi superato.",
        "Riduci il programma o aumenta il limite dei nodi.",
    ),
    (
        "E0115",
        "L'accesso modificabile richiede &let seguito da una variabile.",
        "Usa &let nome come destinazione di getline.",
    ),
    (
        "E0116",
        "Un riferimento richiede & o &let seguito da una variabile.",
        "Scrivi &nome per leggere o &let nome per modificare.",
    ),
    (
        "E0117",
        "Una struct richiede almeno un campo.",
        "Dichiara almeno un campo, ad esempio int x;.",
    ),
    (
        "E0118",
        "Manca la parentesi quadra di chiusura.",
        "Inserisci ].",
    ),
    (
        "E0119",
        "La lunghezza dell'array deve essere un letterale intero.",
        "Indica una lunghezza intera positiva, ad esempio [4].",
    ),
];

impl ParserError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> (&'static str, &'static str, &'static str) {
        DESCRIPTIONS[self as usize]
    }
}
