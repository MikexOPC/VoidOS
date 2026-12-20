# 052: Liste dinamiche `list<T>`

## Contesto
Per scrivere un lexer e un parser di HPL in HPL (auto-compilazione) servono collezioni che crescono dinamicamente a runtime per raccogliere token, stringhe, indici e nodi AST senza conoscere la lunghezza a tempo di compilazione.

## Confronto tra linguaggi
- **Rust (`Vec<T>`)**: tipo posseduto sullo heap (`ptr`, `len`, `cap`), liberazione automatica, controllo dei limiti a runtime, prestiti `&Vec<T>` / `&mut Vec<T>`.
- **Go (`[]T` + `append`)**: sintassi compatta con parentesi quadre vuote, ma mescola vista (slice) e proprietario dell'allocazione, causando aliasing implicito.
- **Zig (`ArrayList(T)`)**: crescita esplicita della capacità sullo heap, controllo rigoroso della memoria e degli errori, nessuna allocazione nascosta.

## Decisione
Adottare il tipo built-in posseduto `list<T>` (confermato dall'utente):
- Dichiarazione: `list<int> numeri = list_new();`, `list<Token> tokens = list_new();`.
- Operazioni built-in:
  - `list_new()`: crea una lista vuota inferendo il tipo `list<T>` dal contesto (variabile o `return`).
  - `list_push(&let lista, valore)`: aggiunge `valore` in fondo, raddoppiando la capacità quando necessario.
  - `list_pop(&let lista)`: rimuove e restituisce l'ultimo elemento (trap/errore se vuota).
  - `list_len(&lista)`: restituisce la lunghezza corrente come `i32`.
- Accesso agli elementi: `lista[i]` in lettura e `let lista[i] = valore;` in scrittura, con controllo dei limiti (`0 <= i < len`) e supporto anche per prestiti `&lista` / `&let lista`.
- Proprietà e sicurezza:
  - `list<T>` è un tipo posseduto (non copiabile, si sposta per valore, prestabile con `&` e `&let`, vietato come globale nella fase attuale).
  - Prima fase: `T` deve essere un tipo copiabile (`int`, interi a larghezza fissa, `bool`, `char`, `float`, `double`, `enum`, `string`, `struct` copiabili e array fissi copiabili).
  - Quota di memoria applicata a runtime in tutti i motori (`run-ir`, CFG e backend nativo LLVM) e liberazione automatica allo scope exit / riassegnazione.

## Conseguenze
- Non entra in conflitto con future slice (`[]T` o `&[T]`).
- Nel backend nativo LLVM tutte le liste usano un'unica struttura runtime C (`HplList`: `data`, `len`, `cap`, `elem_size`, `is_string_elem`) evitando esplosione di codice monomorfizzato e gestendo il reference counting per `list<string>`.

## Fonti
- Rust Standard Library: `std::vec::Vec`.
- Go Language Specification: Slice types e `append`.
- Zig Standard Library: `std.ArrayList`.
- Decisioni interne: 041–042 (ownership e prestiti), 045 (array a lunghezza fissa), 051 (stdlib v0.1).
