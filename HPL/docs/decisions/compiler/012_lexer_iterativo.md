# 012: lexer iterativo in Rust

Stato: adottata per il primo componente implementato.
Data: 2026-10-14.

## Contesto
L'utente autorizza l'implementazione e approva le regole minime per testo e semantica.
Servono token con posizioni senza interpretare o eseguire il programma.

## Confronto
Go usa identificatori Unicode, commenti non annidati e inserimento di alcuni ;.
Rust usa identificatori Unicode e commenti di blocco annidati.
Lua usa una sintassi diversa per commenti e stringhe lunghe.
Il progetto sceglie identificatori ASCII, commenti non annidati e ; espliciti.
Per noi Unicode nei nomi e commenti annidati ampliano regole e casi limite iniziali.
Motivi storici e rimpianti non verificati; non ne attribuiamo.

## Decisione
Scanner iterativo con cursor UTF-8, token come intervalli nel testo originale.
Nessuna dipendenza esterna, regex o ricorsione per il lexer.
Separare posizione, diagnostica, lettura, scansione e CLI.
Preservare stringhe grezze senza attribuire semantica agli escape non concordati.
Numeri interi conservati come testo, senza overflow dovuto alla conversione del lexer.
Parametri di limite espliciti nell'API Rust e default nella CLI.

## Conseguenze
Problema risolto: scansione limitata e diagnostica su testo non fidato.
Beneficiari: parser futuro e autori dei programmi.
Costo: gestione esplicita delle posizioni e test sugli input malformati.
Complessità di scansione O(n), memoria O(t + e), con token ed errori limitati.
Rendering diagnostico limitato dal numero degli errori e dalla dimensione della riga.
Reversibilità: modifica interna possibile; cambi lessicali richiedono aggiornamento della grammatica.

## Fonti
- [Go: lessico](https://go.dev/ref/spec#Lexical_elements).
- [Rust: token](https://doc.rust-lang.org/reference/tokens.html).
- [Lua: convenzioni lessicali](https://www.lua.org/manual/5.4/manual.html#3.1).

## Confini
Nessun risultato di prestazioni viene assunto prima del benchmark.
Le garanzie runtime e il controllo dei tipi non sono ancora implementati.
