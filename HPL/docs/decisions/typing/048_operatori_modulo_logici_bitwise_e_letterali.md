# 048 — Operatori modulo, logici, bitwise, shift e letterali 0x/0b

## Contesto
HPL (Hardware Programming Language) possiede tutti gli interi a larghezza fissa (`i8..u64`), `float`, `double`, `char`, `struct`, `array`, `buffer` e backend nativo LLVM, ma manca di operatori essenziali sia per la programmazione quotidiana (`%`, `!`) sia per l'hardware (`&`, `|`, `^`, `~`, `<<`, `>>` e letterali `0x...` / `0b...`).

## Opzioni studiate (almeno 3 linguaggi)
- **C (C11/C23)**: `%`, `!`, `~`, `&`, `|`, `^`, `<<`, `>>`, `0x`/`0b`. Problemi noti e rimpianti: precedenza di `& | ^` piu' bassa di `== !=` (causa bug `a & b == 0`), shift negativo o `>= bit_width` e' Undefined Behavior, shift destro su interi con segno e' implementation-defined.
- **Rust**: usa `!` sia per NOT logico (`bool`) sia per NOT bitwise (interi); precedenza di `& | ^` piu' alta di `== !=`; `%` troncato verso zero con panic su `0` e `MIN % -1`; `>>` logico su unsigned e aritmetico su signed; shift fuori intervallo `>= bit_width` va in panic in debug (wrap in release).
- **Zig**: usa `!` per `bool` e `~` per bitwise NOT; richiede parentesi o precedenza pulita; shift count controllato rigorosamente (`< bit_width`); `%` richiede divisore non zero e non ha UB; `0x...` e `0b...` standard.

## Decisione
1. **Simboli**: `%`, `!` (solo `bool`), `~` (solo interi), `&`, `|`, `^`, `<<`, `>>` (confermati dall'utente rispetto a `<-`/`->` per evitare l'ambiguita' `x<-1` e tenere libero `->` per `match`/puntatori futuri).
2. **Letterali interi**: aggiunti prefissi `0x`/`0X` (esadecimale) e `0b`/`0B` (binario), soggetti agli stessi controlli di intervallo del tipo atteso (`E0217`).
3. **Precedenza (dal piu' forte al piu' debole)**:
   - unari: `-`, `!`, `~`
   - moltiplicativi: `*`, `/`, `%`
   - additivi: `+`, `-`
   - shift: `<<`, `>>`
   - bitwise AND: `&`
   - bitwise XOR: `^`
   - bitwise OR: `|`
   - confronti: `==`, `!=`, `<`, `<=`, `>`, `>=`
   - logici: `&&`, poi `||`
   Questa gerarchia evita il bug storico del C: `stato & 0x80 != 0` significa `(stato & 0x80) != 0`.
4. **Semantica sicura (zero UB)**:
   - `%`: solo interi dello stesso tipo; resto troncato verso zero (`a == (a / b) * b + a % b`); divisore `0` -> errore `E0404` / trap; `MIN % -1` su signed -> errore `E0403` / trap.
   - `&`, `|`, `^`, `~`: solo interi dello stesso tipo; risultato nello stesso tipo (senza overflow).
   - `<<`, `>>`: operandi interi dello stesso tipo; se il conteggio e' `< 0` oppure `>= larghezza_in_bit` del tipo -> errore `E0403` / trap; `<<` tronca/maschera alla larghezza del tipo (shift logico bit a bit); `>>` e' logico su `u8/u16/u32/u64` e aritmetico (estensione del segno) su `i8/i16/i32/i64`.

## Conseguenze
- HPL copre tutte le operazioni bit a bit e modulari necessarie per algoritmi e basso livello senza introdurre UB.
- La scelta su `<<`/`>>` e sulla precedenza e' irreversibile dopo la 1.0 ed e' stata concordata prima dell'implementazione.
- Rimangono futuri gli operatori composti (`+=`, `&=`, ecc.) e la rotazione dei bit.
