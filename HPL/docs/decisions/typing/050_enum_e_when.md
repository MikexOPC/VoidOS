# 050 — Tipi `enum` e selezione esaustiva `when`

## Contesto
Per costruire programmi strutturati (macchine a stati, UI, e il futuro compilatore HPL self-hosted) servono tipi somma nominali (`enum`) e una selezione esaustiva sicura senza numeri magici ne' `break` dimenticabili.

## Opzioni studiate (3 linguaggi)
- **C**: `enum` convertibile implicitamente a `int` (errori silenziosi di tipo) e `switch` con fallthrough se manca `break`.
- **Rust**: `enum` fortemente tipizzati + `match` esaustivo senza fallthrough; usa `::` (`Stato::Pronto`) e `=>`.
- **Kotlin / Zig**: `when` (Kotlin) usa `->` ed e' leggibile come frase naturale; Zig usa `.` per le varianti e controllo di esaustivita' rigoroso a tempo di compilazione.

## Decisione (approvata dall'utente)
1. **Parole chiave**: `enum` per la dichiarazione e `when` per la selezione (con freccia `->` e wildcard `_`).
2. **Dichiarazione `enum` (Fase 1, varianti senza payload)**:
   ```hpl
   enum Stato {
       Pronto,
       InCorso,
       Errore
   }
   ```
   - Almeno una variante; virgola finale facoltativa; nomi univoci tra `enum`, `struct`, funzioni e tipi primitivi.
   - Accesso con il punto: `Stato.Pronto` (coerente con `punto.x`).
   - Tipo distinto e copiabile: supporta `==`, `!=`, variabili, parametri, return, `struct` e `array`; **nessuna** conversione implicita verso `int` o altri `enum`.
3. **Istruzione `when`**:
   ```hpl
   when (stato) {
       Stato.Pronto -> { ... }
       Stato.InCorso -> { ... }
       _ -> { ... }
   }
   ```
   - L'espressione target viene valutata **una sola volta**.
   - Su `enum`: ogni ramo e' una variante dello stesso `enum` o `_`; niente varianti duplicate; **esaustivita' obbligatoria** (tutte le varianti coperte oppure `_`).
   - Su interi: ogni ramo e' un letterale intero valido per il tipo oppure `_` (obbligatorio per esaustivita').
   - Niente fallthrough tra rami. Se tutti i rami terminano con `return`, il `when` soddisfa il percorso di ritorno della funzione.
4. **Rappresentazione e backend**: in fase di lowering (dopo tutti i controlli semantici) le varianti diventano discriminanti `i32` (`0..N-1`) e `when` si abbassa in selezioni strutturate con valutazione singola, funzionando identicamente su `run-ir`, CFG e backend nativo LLVM (`-O2`).

## Conseguenze
- Pone il primo mattone chiave per il self-hosting e apre la strada alla Fase 2 (varianti con dati per `Option`/`Result`).
- Le parole chiave `enum`, `when` e il simbolo `->` sono scelte stabili.
