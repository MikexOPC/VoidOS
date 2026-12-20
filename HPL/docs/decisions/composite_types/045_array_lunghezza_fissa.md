# 045: array a lunghezza fissa (prima fase)

## Stato e contesto
2026-12-16: decisione approvata dall'utente dopo il completamento delle struct ([044](../memory/044_struct_e_array_scelte.md), fasi 1-5).
Specifica approvata: [array](../../language_specification/composite_types/arrays.md).

## Problema, beneficiari, costo, reversibilità
Risolve: memorizzare sequenze omogenee a lunghezza nota senza allocazioni dinamiche o slice.
Serve a chi scrive codice di sistema, tabelle fisse e librerie `core`.
Costo: token `[` e `]`, sintassi di tipo/letterale/indice, tipo `Array` in semantica/IR/CFG, controlli a runtime e quota.
Rimovibile solo prima che esistano programmi stabili che li usano; estendibile dopo (tipi posseduti, matrici) senza rompere il codice.

## Riferimenti studiati
- Rust (`doc.rust-lang.org/reference/types/array.html`): `[T; N]` con lunghezza costante nel tipo; sempre inizializzati; lista `[a, b]` o ripetizione `[val; N]` (con `Copy`); `[T; 0]` ammesso; indici `usize` controllati a runtime (panic fuori limite).
- Go (`go.dev/ref/spec#Array_types`): `[N]T` con lunghezza nel tipo; valore copiato ad assegnazione/passaggio; composizione `[3][5]int`; indici interi controllati a runtime; `len(a)` integrato.
- Zig (`ziglang.org/documentation/master/#Arrays`): `[N]T` contiguo in memoria; lunghezza nota a compile-time; `[0]T` ammesso (zero byte, mai indicizzabile); indici controllati nei profili sicuri; `.len`.
- C (contrasto): `int dati[4]` decade a puntatore, permette memoria non inizializzata e accessi fuori limite (UB). HPL mantiene solo la forma `int dati[4]` evitando tutti e tre i difetti.

## Decisioni approvate
- **A1 (Elementi copiabili)**: nella prima fase gli elementi sono solo tipi copiabili (`bool`, interi, `string`, struct copiabili). Niente `buffer`, struct non copiabili né array annidati (`int m[2][3]`) ora.
- **C1 (Inizializzazione completa)**: nessun elemento non inizializzato né riempimento silenzioso. Si usa lista completa `[a, b, c]` oppure ripetizione `[valore; N]`.
- **L1 (Lunghezza)**: costante intera nel tipo, minimo `1`, massimo `1024` elementi per singolo array; quota runtime dedicata sugli elementi vivi.
- **N2 (Composizione)**: array 1D ammessi come variabili locali/globali, parametri, risultati e campi di struct (`struct Riga { int valori[4]; }`).
- **S1/M1 (Sintassi e accesso)**: dichiarazione `int dati[4]` (e `int dati[4]: u8`); ritorno `function f(): int[4]` (o `u8[4]`); lettura `dati[i]`; modifica singola `let dati[i] = x;` (più modifiche = più righe o ciclo `for`); indice `int` (`i32`, come `buffer_get`); prestiti `&dati` e `&let dati`; nessun `==` tra array.

## Conseguenze e limiti
- Nuovi token `[` e `]`; nuovi errori `E0118`, `E0119`, `E1201`-`E1207`.
- Un array è sempre copiabile nella prima fase (come una struct copiabile); `run` (AST) lo rifiuta con `E0402`, mentre `run-ir` e il grafo lo eseguono.
- Rinvii espliciti: array di `buffer`/struct mobili, array 2D, lunghezza `0`, slice e `len` generica.

## Fasi di implementazione
1. Decisione, specifica e `grammar.ebnf` (fatto).
2. Lexer (`[` e `]`), parser e AST con test (fatto).
3. Analisi semantica (`E1201`-`E1205`) e moduli (fatto).
4. IR, CFG e verifica (fatto).
5. Esecuzione in `run-ir` e nel grafo (`E1206`, `E1207`), test differenziali ed esempi (fatto).
