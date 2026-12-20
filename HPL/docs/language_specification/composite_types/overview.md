# Tipi composti: struct e array (specifica proposta)

## Scopo e stato
Raggruppare dati in struct e sequenze omogenee in array a lunghezza fissa.
Struct (decisione [044](../../decisions/memory/044_struct_e_array_scelte.md)): fasi 1-5 completate (`run-ir` e grafo; `run` AST no).
Array (decisione [045](../../decisions/composite_types/045_array_lunghezza_fissa.md)): specifica approvata il 2026-12-16, implementazione in corso.

## Funzionamento
- [Struct](structs.md): dichiarazione, creazione, campi, copia e spostamento.
- [Array](arrays.md): dichiarazione `int dati[4]`, creazione `[a, b]` / `[v; N]`, indici controllati e prestiti.
Le struct usano le regole della [042](../memory/owned/overview.md): proprietario unico, riferimenti per una chiamata.

## Principi
Una struct è un valore. Se tutti i campi sono copiabili si copia, altrimenti si sposta.
Nessun campo è nullo o non inizializzato: la creazione richiede tutti i valori.
Nessuna ereditarietà, nessun metodo, nessun costruttore scritto dall'utente.

## Confini
Non introduce puntatori, generici, slice, vettori ridimensionabili, unione di tipi né layout di memoria garantito.
Riferimenti restituibili o memorizzati in campi richiedono annotazioni di durata: decisione futura.
