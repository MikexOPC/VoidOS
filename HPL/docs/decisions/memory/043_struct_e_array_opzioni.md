# 043: struct e array, opzioni (proposta)

## Stato e contesto
2026-10-30: opzioni; le scelte sono nella [044](044_struct_e_array_scelte.md). Nessun codice. L'utente ha scelto di procedere con
struct e array (dopo la [042](042_ownership_livello_c_prima_fase.md)). Vincoli dati: proprietario unico, riferimenti
solo per una chiamata, nessun generico, `buffer` già copre i byte (sequenza posseduta a lunghezza fissa).

## Problema, beneficiari, costo, reversibilità
Risolve: raggruppare dati e avere sequenze di valori per scrivere programmi reali, oggi impossibile. Serve a chi scrive
librerie e sistemi. Costo: nuovo token `.`, dichiarazioni di tipo, regole di copia/spostamento per campi ed elementi,
accessi ai campi nei prestiti, diagnostiche. Rimovibile solo prima che esistano programmi che le usano.

## Riferimenti studiati
- Rust: `struct` nominali con campi; array `[T; N]` con lunghezza costante nel tipo, sempre inizializzati, indici
  controllati a runtime. [Array](https://doc.rust-lang.org/reference/types/array.html). Copia solo con `Copy` esplicito.
- Go: array come valori (copiati ad assegnazione), la lunghezza è parte del tipo; le slice sono viste con puntatore e
  lunghezza che condividono i dati. [Slice e array](https://go.googlesource.com/go/+/go1/doc/articles/slices_usage_and_internals.html).
  Le struct si passano per valore. Testo ufficiale della specifica non letto per intero.
- Zig: array a lunghezza nota nel tipo, slice con puntatore e lunghezza. Dettagli ufficiali non verificati
  (risultati solo da guide). Le slice richiedono riferimenti che escono dalla chiamata: qui rinviate (042).

## Opzioni per le struct
- S1: struct nominale con campi tipizzati, valore posseduto; copiabile solo se tutti i campi lo sono (derivato).
- S2: come S1 ma copia solo con parola chiave dedicata: più verboso, nessun cambio silenzioso se si aggiunge un buffer.
- S3: classi con metodi e ereditarietà: fuori scopo per un linguaggio di sistema minimo.
Accesso `s.campo`, assegnazione `let s.campo = x;`, creazione a campi nominati o posizionale. Prestiti `&s`, `&let s`
validi per la chiamata; i campi si prestano solo tramite la struct intera.

## Opzioni per gli array
- A1: array di lunghezza costante nel tipo, elementi di un tipo copiabile; valore come in Go; indici controllati.
- A2: array di qualsiasi tipo, anche posseduto: richiede spostamento per elemento, prestiti di elementi, rilascio parziale.
- A3: rinviare gli array finché non esistono i generici; per ora basta `buffer`.
- Slice e vettori ridimensionabili: rinviati, richiedono riferimenti restituibili con durata o generici.

## Raccomandazione
Prima le struct (S1), poi gli array A1 con elementi copiabili; slice e vettori dopo. Motivo: le struct sono la parte più
richiesta, riusano movimento e prestiti senza nuove regole di durata; A1 aggiunge solo l'indice controllato.
Rischio di S1: aggiungere un buffer a una struct la rende da copiabile a mobile e rompe il codice che la copiava.

## Scelte da fare con l'utente
1. Ordine; 2. creazione della struct; 3. regola di copia; 4. sintassi degli array. Dopo le scelte, specifica prima del codice.

## Non verificato
Specifiche ufficiali di Go e Zig; nessun confronto di prestazioni.
