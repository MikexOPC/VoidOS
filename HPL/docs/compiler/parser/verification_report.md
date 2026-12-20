# Verifica del parser iniziale

## Scopo
Registrare verifiche e limiti dell'implementazione del 2026-10-14.

## Correttezza e qualità
Cargo test --offline: 57 test superati, inclusi 30 del parser e 6 end-to-end.
Cargo fmt --check e cargo clippy --offline --all-targets -- -D warnings superati.
Verificate precedenze aritmetiche e logiche, parentesi e associatività.
Verificati firme, variabili, let, const, ++, chiamate, return, if, while e for.
Verificata distinzione sintattica fra chiamata di conversione e dichiarazione.
L'AST usa indici: una catena di 10000 operazioni è analizzata e liberata senza drop ricorsivo.
La grammatica unica corrisponde al sottoinsieme del parser, senza copie separate.

## Errori e sicurezza
Messaggi E0101-E0112 confrontati esattamente; E0104 verifica anche il rendering.
Limiti E0113/E0114 testati; profondità richiesta oltre il tetto viene limitata.
Verificati input con 1000 parentesi, if annidati e catene else-if.
Verificati recupero da due errori, ripresa su funzione successiva e limite di errori.
Verificate posizioni EOF con terminatori misti e BOM iniziale.
256 input generati verificano terminazione e determinismo.
Errori lessicali impediscono diagnostica sintattica a cascata.
Nessun unsafe o esecuzione del codice durante l'analisi.

## Prestazioni
Benchmark release: 50 analisi del percorso lexer+parser per dimensione.
1815 byte: 3804 microsecondi totali; 18015: 47767; 180015: 438588.
File: benchmarks/results/2026_10_14_initial_parser.csv.
Primo benchmark del parser; non esiste una sua baseline precedente.
Lexer dopo l'integrazione: 1213, 12338, 179790 microsecondi totali sulle tre dimensioni.
Baseline lexer: 1364, 18046, 187160; nessuna regressione oltre 10% osservata.
Le misure locali non sono una prova generale di prestazioni; memoria massima non misurata.
Nessuna ottimizzazione introdotta; costo previsto O(n) con precedenze fisse.

## Manutenibilità e ricerca
AST, parser e diagnostica separati, nessuna dipendenza esterna nuova.
Decisione 014 documenta confronto LLVM, Go e Lua prima del codice.
Docs, glossario, roadmap e changelog aggiornati.
Struttura e limiti di lunghezza verificati sui file modificati.

## Limiti
Tipi, scope, const, unicità di main e percorsi return restano all'analisi semantica.
Non esegue programmi o genera codice; non implementa classi, moduli o decimali.
Copertura strumentata e campagna cargo-fuzz non eseguite.
I messaggi dei limiti hanno test esatti; rendering completo non verificato per ciascuno.
Errore di scrittura, lettura dopo apertura e tutte le varianti di recupero non simulate.
Gli AST parziali con errori non devono essere usati per esecuzione o compilazione.
