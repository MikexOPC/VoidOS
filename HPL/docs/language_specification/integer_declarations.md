# Dichiarazioni intere

## Scopo e stato
Registrare la scelta dell'utente su int e sul suffisso di tipo.
Regole concordate il 2026-10-14; default aggiornato il 2026-10-16 dalla [decisione 035](../decisions/typing/035_tipi_interi_e_int_a_32_bit.md).

## Regole approvate
- INTEGER-001: int senza suffisso indica i32, un intero con segno di 32 bit.
- INTEGER-002: dopo il nome si può indicare : seguito dal tipo intero scelto.
- INTEGER-003: il suffisso determina il tipo durante la compilazione.
- INTEGER-004: la dimensione della variabile non cambia durante l'esecuzione.
- INTEGER-005: la stessa forma vale per i parametri delle funzioni.
- INTEGER-006: un parametro int senza suffisso usa i32.
- INTEGER-007: let non è introdotto come alternativa alle dichiarazioni int.
Let è invece approvato per riassegnare: vedere [variabili](variables/assignment_and_conversion.md).

## Forme concordate
Variabile: int seguito dal nome, eventualmente : i64, e inizializzazione.
Parametro: int seguito dal nome, eventualmente : i64.
- INTEGER-008: i suffissi ammessi sono u8, i16, i32, u32, i64 e u64; altri suffissi sono errori.
Esempio: `int byte: u8 = 255;`.

## Requisiti di verifica
- Dichiarazione int senza suffisso: tipo risolto i32.
- Dichiarazione int con suffisso i64: tipo risolto i64.
- Parametro int con suffisso i64: stesso tipo della dichiarazione equivalente.
- Parametro int senza suffisso: tipo risolto i32.
I test eseguibili e i casi diagnostici seguiranno la grammatica completa.

## Confini
Inizializzazione obbligatoria e overflow controllato sono approvati; le ABI restano aperte.
Intervalli: u8 0..255, i16 -32768..32767, i32 -2147483648..2147483647, u32 0..4294967295, i64 e u64 come in Rust.
Letterali contestuali e intervalli sono definiti in variables/primitive_types.md.
Non decide se sia ammesso un suffisso nel punto di ingresso main.
Tutti i risultati interi sono verificati; float, double e char restano da completare.
Non definisce int come tipo di dimensione dipendente dalla piattaforma.

## Motivazione
- [Decisione 004](../decisions/004_interi_con_suffisso.md).
