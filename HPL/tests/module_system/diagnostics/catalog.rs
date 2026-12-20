use language_compiler::diagnostics::{ErrorKind, ModuleError};

const DESCRIPTIONS: &[(ModuleError, &str, &str, &str)] = &[
    (
        ModuleError::Directive,
        "E0801",
        "Direttiva #use non valida.",
        "Usa #use \"file.hpl\"; prima delle dichiarazioni.",
    ),
    (
        ModuleError::ImportOrder,
        "E0802",
        "Le direttive #use devono precedere le dichiarazioni.",
        "Sposta #use all'inizio del file.",
    ),
    (
        ModuleError::PublicDeclaration,
        "E0803",
        "Public e ammesso solo sulle funzioni ordinarie.",
        "Scrivi public function oppure rimuovi public.",
    ),
    (
        ModuleError::InvalidPath,
        "E0804",
        "Percorso del modulo non ammesso.",
        "Usa un percorso relativo .hpl dentro il progetto, con / e senza .. o escape.",
    ),
    (
        ModuleError::ReadModule,
        "E0805",
        "Impossibile leggere il modulo richiesto.",
        "Controlla che il percorso indichi un file sorgente regolare e leggibile.",
    ),
    (
        ModuleError::Cycle,
        "E0806",
        "Importazione circolare fra moduli.",
        "Rimuovi una dipendenza dalla catena indicata.",
    ),
    (
        ModuleError::ResourceLimit,
        "E0807",
        "Limite delle risorse del progetto superato.",
        "Riduci file, dipendenze o sorgenti, oppure aumenta i limiti del progetto.",
    ),
    (
        ModuleError::ImportedMain,
        "E0808",
        "Un modulo importato non puo definire main.",
        "Mantieni main soltanto nel file iniziale.",
    ),
    (
        ModuleError::NameConflict,
        "E0809",
        "Due funzioni distinte hanno lo stesso nome visibile.",
        "Rinomina una funzione oppure rimuovi una delle importazioni.",
    ),
    (
        ModuleError::FileContext,
        "E0810",
        "Le importazioni richiedono un contesto di file.",
        "Usa la CLI oppure load_project per analizzare il programma completo.",
    ),
];

// ====== test_module_diagnostic_catalog_matches_exact_messages ====== //
#[test]
fn test_module_diagnostic_catalog_matches_exact_messages() {
    for &(error, code, message, suggestion) in DESCRIPTIONS {
        assert_eq!(
            ErrorKind::Module(error).describe_error(),
            (code, message, suggestion)
        );
    }
}
