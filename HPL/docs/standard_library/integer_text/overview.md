# Parsing del testo decimale

## Scopo
Produrre un intero di un tipo scelto (u8, i16, i32, u32, i64, u64) da testo completo, con formato rigoroso e intervallo verificato.

## Funzionamento
Parse_integer_text(testo, IntegerKind) è un'API Rust pura, aggiunte alla libreria standard.
Input &str, output Result del tipo richiesto con IntegerTextError, nessuna copia dei byte.
Prima passata: segno facoltativo e cifre ASCII obbligatorie, senza altre forme.
Terza passata: parsing i128 controllato della libreria Rust, poi verifica dell'intervallo del tipo con IntegerKind::contains.
La validazione del formato precede qualsiasi errore di intervallo, anche per testi molto lunghi.
Costo O(n) nei byte, memoria aggiuntiva O(1), nessun accumulo numerico non controllato.
L'analisi semantica verifica nomi riservati, arità e argomento string, senza eseguire il parsing.
Il runtime riceve un solo Value::Text già valutato e lo conserva immutabile.
Gli errori della libreria diventano diagnostiche sulla chiamata HPL completa.
Il programma di esempio legge l'età, la interpreta come int (i32) e calcola anni + 1.

## Confini
Solo base dieci e formato approvato: nessun trim, base configurabile o cifra Unicode.
La libreria pura non legge input; la CLI usa getline e le sue quote preesistenti.
Il chiamante Rust può fornire testo più lungo dei limiti HPL: il costo resta lineare.
Le azioni del runtime non conteggiano separatamente ogni byte elaborato.
Nessun recupero dagli errori, eccezione, dipendenza o tipo HPL nuovo.
Ricerca e approvazione: decisione 026; regole in language_specification/standard_library/integer_text.md.
- [Verifiche e prestazioni](verification_report.md).
