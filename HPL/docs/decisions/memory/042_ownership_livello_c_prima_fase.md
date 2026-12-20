# 042: ownership di livello C, prima fase

## Stato e contesto
2026-10-30: scelte dell'utente sulle opzioni della [041](041_primo_tipo_posseduto_opzioni.md). Nessun codice.
Specifica da approvare: [tipi posseduti](../../language_specification/memory/owned/overview.md).

## Decisioni dell'utente
- Livello C: riferimenti alla Rust (`&` condiviso, esclusivo), non solo convenzioni di passaggio (B, raccomandata).
- Sintassi: `&x` condiviso e `&let x` esclusivo; `&let` unifica la forma di `getline(&let nome)`.
- Durata: solo inferita, senza annotazioni; in questa fase i riferimenti non escono dalla chiamata.
- Primo tipo: `buffer` di byte a dimensione fissa, con indici controllati; copia solo esplicita; rilascio a fine scope.

## Interpretazione dichiarata (scelta più semplice, da confermare)
La prima fase è un sottoinsieme di C: riferimenti di seconda classe, validi solo per una chiamata. È l'unico modo di
avere durata inferita senza costruire NLL. Riferimenti restituibili o memorizzabili richiedono annotazioni di durata e
una nuova decisione. Così la fase iniziale ha lo stesso costo di B e non chiude la strada a C completo.

## Conseguenze
- Il controllo vive sul grafo (038): disponibilità per gli spostamenti, esclusività dei prestiti per chiamata.
- `check` dovrà costruire IR e grafo, non più solo l'analisi dell'AST: cambio di architettura, da documentare al momento.
- `run` (interprete dell'AST) NON supporterà buffer: lo rifiuterà con errore chiaro. Supporto in `run-ir` e nel grafo.
  Alternativa scartata per semplicità: duplicare spostamenti e rilasci nell'AST.
- Nuove parole riservate di libreria: `buffer_new`, `buffer_len`, `buffer_get`, `buffer_set`, `buffer_copy`; nuovo
  limite `maximum_buffer_bytes`; nuovi codici E1001-E1007 (provvisori).
- Il rilascio è deterministico ma privo di codice utente: nessun distruttore osservabile.

## Costo, reversibilità
Costo: parser (marcatori `&`), semantica, IR e grafo (passi di spostamento, prestito, rilascio), esecutori, diagnostiche.
Rimovibile solo prima che esistano programmi che usano `buffer`; dopo serve una nuova decisione e migrazione.
Rischio: `&let` e `&` cambiano un token già usato; la sintassi di `getline` non cambia.

## Fasi proposte (una alla volta, ognuna con test, docs e benchmark)
1. Specifica approvata (fatto). 2. Lexer, parser e AST (fatto 2026-10-30: nessuna modifica al lexer, che già produce &; parser, AST, E0116 e E0224 provvisorio). 3. Semantica dei tipi e dei nomi riservati (fatto 2026-10-30; E1003 sostituito da E0206, aggiunti E1008, E1009, E0225; spostamenti E1001 nella fase 4).
4. IR e grafo: passi di spostamento e prestito con controllo sul grafo (fatto 2026-10-30; il rilascio resta implicito nella fine dello scope, senza passi espliciti; check costruisce IR e grafo). 5. Esecutori e quote (fatto 2026-10-30: valore buffer con handle condiviso, spostamento con segnaposto, prestito per clonazione dell'handle, quota maximum_buffer_bytes, E1006 e E1007; run (AST) resta escluso).
6. Esempi, `check` sul grafo e documentazione per gli utenti.

## Fonti
Quelle di [037](037_base_memoria_e_compatibilita.md) e [041](041_primo_tipo_posseduto_opzioni.md); nessuna nuova.
