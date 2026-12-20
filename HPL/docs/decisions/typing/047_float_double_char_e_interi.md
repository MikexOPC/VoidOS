# 047: tipi float, double, char e interi i8, u16

## Stato e contesto
2026-12-17: decisione approvata dall'utente dopo il consolidamento del backend LLVM ([046](../compiler/046_backend_nativo_llvm.md)).
Obiettivo: completare i tipi primitivi a larghezza fissa (`i8`, `u16`, `float`, `double`, `char`) dal lexer al backend nativo LLVM.

## Problema, beneficiari, costo, reversibilità
Risolve: finora `float`, `double`, `char`, `i8` e `u16` erano solo riservati o differiti. Servono per calcolo numerico, elaborazione di caratteri Unicode e codice a basso livello a larghezza esatta.
Costo: nuovi token letterali (`3.14`, `'A'`), tipi `Float(F32/F64)` e `Char` in semantica/IR/CFG, `run-ir`, grafo e backend LLVM (`float`/`double`/`i32` Unicode).
Rimovibile solo prima di programmi stabili che li usano.

## Riferimenti studiati
- Rust (`doc.rust-lang.org/reference/types/numeric.html`, `textual.html`): `f32`/`f64` IEEE-754 (`1.0 / 0.0 = inf`, `0.0 / 0.0 = NaN`, niente panic su `/ 0.0`); `char` = valore scalare Unicode a 4 byte (`U+0000..U+10FFFF` esclusi surrogati).
- Go (`go.dev/ref/spec#Numeric_types`): `float32`/`float64` IEEE-754; `rune` = punto di codice Unicode a 32 bit.
- C: `float`/`double` IEEE-754; `char` = 1 byte (insufficiente da solo per UTF-8).

## Scelte approvate (F1 + CH1 + I1)
- **Interi completi (`I1`)**: aggiunti `i8` e `u16` (completando `i8/u8`, `i16/u16`, `i32/u32`, `i64/u64`, con `int = i32`), comprese conversioni `i8(x)`/`u16(x)` e `parse_i8`/`parse_u16`. `usize`/`isize` restano futuri.
- **Decimali (`F1`)**: `float` (IEEE-754 32 bit) e `double` (IEEE-754 64 bit); letterali `3.14` (default `double` senza contesto); operatori `+`, `-`, `*`, `/`, `-x` e confronti `== != < <= > >=` tra tipi uguali; divisione per `0.0` secondo IEEE-754 (`inf`/`NaN`); conversioni esplicite `float(x)`, `double(x)` e verso interi (errore a runtime su `NaN`, `inf` o fuori intervallo); `print("%f", x)` con 6 decimali fissi (coerente con C `printf`).
- **Caratteri (`CH1`)**: `char` = valore scalare Unicode a 32 bit (`'A'`, `'è'`, `'€'`, escape `'\n'`, `'\''`, `'\\'`, `'\0'`); confronti `== != < <= > >=`; niente aritmetica diretta; conversione esplicita `u32(c)`; `print("%c", c)` in UTF-8.
- Tutti i nuovi tipi sono copiabili e ammessi in variabili, parametri, risultati, struct e array.

## Fasi di implementazione
1. Decisione 047 e aggiornamento di `grammar.ebnf` e `primitive_types.md` (fatto).
2. Lexer, parser, AST e `IntegerKind` (`i8`, `u16`, `float`, `double`, `char`).
3. Semantica, IR e CFG.
4. Runtime (`run-ir`, grafo) e backend nativo LLVM (`hplc build`), con test differenziali.
