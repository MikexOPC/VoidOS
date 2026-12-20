# 035: tipi interi u8, i16, i32, u32, i64, u64 e int a 32 bit

Stato: adottata. Sostituisce il default di int della [decisione 004](../004_interi_con_suffisso.md).
Data: 2026-10-16. Approvata dall'utente: nuovi tipi, int = i32, float/double rinviati.

## Contesto
Il catalogo conteneva solo i16 e i64, con int = i16. Un linguaggio di sistema ha bisogno di
interi senza segno e di larghezze usuali; int a 16 bit sorprende e complica FFI e ABI.

## Opzioni studiate (non verificato su fonti web in questa sessione)
- Rust: i8..i128, u8..u128, isize/usize; nessun default implicito per i tipi nelle API.
- Go: int e uint dipendenti dalla piattaforma, più tipi a larghezza fissa.
- C: int di almeno 16 bit, in pratica 32; unsigned con avvolgimento, che HPL rifiuta (OVERFLOW-001).
- Zig: interi di larghezza arbitraria, overflow rilevato in debug.

## Decisione
- Tipi ammessi dopo il suffisso: u8, i16, i32, u32, i64, u64. int senza suffisso = i32.
- Un solo tipo condiviso, IntegerKind (src/integer_kind.rs), con intervallo e nome.
- I valori intermedi sono i128; ogni risultato è verificato contro l'intervallo del tipo.
- Percorso veloce in i64 per le quattro operazioni (src/integer_arithmetic.rs).
- Negazione di un tipo senza segno: E0216; letterale negativo senza segno: E0217.
- Conversioni int(x), u8(x), ... e parse_int, parse_u8, ... per ogni tipo; stessi controlli E0403/E0602.
- Nessun tipo dipendente dalla piattaforma: usize/isize non esistono.

## Conseguenze
Cambiamento che rompe i programmi: int = i32 e i letterali senza contesto sono i32.
Esempi e test con `): i16` restituivano int: riscritti in `): int`.
Costo misurato (5 minimi/10 mediane alternati): al massimo +8% su cpu/input; file in
benchmarks/results/integer_kinds/2026_10_16_engines.csv. Il rumore dei benchmark è alto.
Rimuovibile: sì; un tipo si aggiunge o toglie in IntegerKind.
Mancano i8 e i128 (non richiesti): asimmetria da valutare, vedere known_issues.md.

## Fonti
Nessuna consultata online.

## Precisazione successiva
La [039](../tooling/039_verifica_fonti_cli_e_interi.md) aggiunge fonti verificate e precisa
il confronto Zig e il massimo osservato nel CSV (+8,5% delle mediane).
