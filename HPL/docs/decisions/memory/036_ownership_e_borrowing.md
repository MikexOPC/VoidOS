# 036: modello di memoria con ownership e borrowing

Stato: adottata come direzione; nessuna sintassi né codice ancora.
Data: 2026-10-16. Scelta dell'utente, diversa dalla raccomandazione iniziale (manuale + unsafe).

## Contesto
Il progetto vuole essere un linguaggio di sistema: niente garbage collector obbligatorio,
niente comportamento indefinito (AGENTS.md sezione 3). Oggi esistono solo valori interi, bool e
string con conteggio dei riferimenti nel runtime; il linguaggio non ha puntatori né array.

## Opzioni studiate (non verificato su fonti web in questa sessione)
- Rust: ownership, borrowing e lifetime verificati a compile time; curva di apprendimento ripida.
- C e Zig: gestione manuale; Zig aggiunge allocatori espliciti e controlli in debug.
- Go e Java: garbage collector; sicuro e semplice, ma con pause e runtime obbligatorio.
- Swift: conteggio dei riferimenti automatico; costo a runtime e cicli.

## Decisione
- Direzione: valori con un unico proprietario, spostamento per default, prestiti condivisi
  (sola lettura) o esclusivi (scrittura) con regole verificate staticamente.
- Un blocco unsafe esplicito resterà necessario per hardware, FFI e sistemi operativi.
- Sintassi e regole esatte (lifetime, riferimenti, tipi copiabili) sono da decidere con una
  specifica dedicata prima di scrivere codice; &let di getline non è ancora un riferimento.

## Conseguenze
Prerequisito tecnico: un'IR a grafo di flusso (blocchi e archi) su cui calcolare i prestiti;
l'IR attuale è un albero. Ordine: IR a CFG, poi puntatori/array, poi il controllo dei prestiti.
Costo alto in complessità del compilatore e dei messaggi di errore (standard Rust/Elm).
Rimuovibile: sì finché non esistono costrutti che la usano; dopo, solo con una nuova decisione.
Rischio: senza il controllo dei prestiti, puntatori e array non devono essere introdotti.

## Fonti
Nessuna consultata online.

## Precisazione successiva
La [037](037_base_memoria_e_compatibilita.md) aggiunge fonti verificate e sostituisce l'ordine
ambiguo sopra: prima CFG e analisi, poi nuovo tipo posseduto e controlli disponibili insieme.
String conserva la semantica condivisa attuale, confermata dall'utente il 2026-10-16.
