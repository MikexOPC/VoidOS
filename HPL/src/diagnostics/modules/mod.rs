#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ModuleError {
    Directive,
    ImportOrder,
    PublicDeclaration,
    InvalidPath,
    ReadModule,
    Cycle,
    ResourceLimit,
    ImportedMain,
    NameConflict,
    FileContext,
}

const DESCRIPTIONS: &[(&str, &str, &str)] = &[
    (
        "E0801",
        "Direttiva #use non valida.",
        "Usa #use \"file.hpl\"; prima delle dichiarazioni.",
    ),
    (
        "E0802",
        "Le direttive #use devono precedere le dichiarazioni.",
        "Sposta #use all'inizio del file.",
    ),
    (
        "E0803",
        "Public e ammesso solo sulle funzioni ordinarie.",
        "Scrivi public function oppure rimuovi public.",
    ),
    (
        "E0804",
        "Percorso del modulo non ammesso.",
        "Usa un percorso relativo .hpl dentro il progetto, con / e senza .. o escape.",
    ),
    (
        "E0805",
        "Impossibile leggere il modulo richiesto.",
        "Controlla che il percorso indichi un file sorgente regolare e leggibile.",
    ),
    (
        "E0806",
        "Importazione circolare fra moduli.",
        "Rimuovi una dipendenza dalla catena indicata.",
    ),
    (
        "E0807",
        "Limite delle risorse del progetto superato.",
        "Riduci file, dipendenze o sorgenti, oppure aumenta i limiti del progetto.",
    ),
    (
        "E0808",
        "Un modulo importato non puo definire main.",
        "Mantieni main soltanto nel file iniziale.",
    ),
    (
        "E0809",
        "Due funzioni distinte hanno lo stesso nome visibile.",
        "Rinomina una funzione oppure rimuovi una delle importazioni.",
    ),
    (
        "E0810",
        "Le importazioni richiedono un contesto di file.",
        "Usa la CLI oppure load_project per analizzare il programma completo.",
    ),
];

impl ModuleError {
    // ====== describe_error ====== //
    pub fn describe_error(self) -> (&'static str, &'static str, &'static str) {
        DESCRIPTIONS[self as usize]
    }
}
