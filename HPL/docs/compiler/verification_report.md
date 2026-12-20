# Verifica del primo lexer

## Scopo
Registrare esito, limiti e revisione della prima implementazione.
Data: 2026-10-14; pacchetto 0.1.0; Rust e Cargo 1.98.1; Windows.

## Correttezza
Cargo test --offline: 25 test superati, inclusi 4 test end-to-end della CLI.
Esempi basic_program e functions_and_loop verificati come sequenze lessicali.
Sono testati operatori, commenti, stringhe grezze, posizioni e recupero dopo errori.
Tutti i codici E0001-E0009 hanno verifiche sul messaggio; E0003 ha rendering esatto.
Non sono ancora test di esecuzione dei programmi del nuovo linguaggio.

## Qualità e manutenibilità
Cargo fmt --check e cargo clippy --offline --all-targets -- -D warnings superati.
Limiti di file, funzioni e separatori verificati sui sorgenti Rust.
Nessun unsafe, dipendenza esterna, stato globale modificabile o codice di fase futura.
Source_reader, lexer, diagnostics e command_line separano le responsabilità.
La CLI è uno strumento di sviluppo iniziale, non la CLI completa pianificata.

## Sicurezza ed errori
Test su limiti di byte, righe, token, errori e UTF-8 non valido.
Test su NUL, commenti/stringhe non terminati e caratteri non riconosciuti.
256 input generati deterministicamente verificano terminazione e determinismo.
Scanner iterativo senza ricorsione; letterali interi non convertiti nel lexer.
Nessuna esecuzione del codice del sorgente durante la scansione.
Limiti configurabili nell'API Rust; CLI usa default.

## Prestazioni
Cargo bench --offline --bench lexer_throughput: completato in build release.
50 scansioni per dimensione; risultati in benchmarks/results/2026_10_14_initial_lexer.csv.
1800 byte: 1364 microsecondi totali; 18000: 18046; 180000: 187160.
Carico: dichiarazioni ripetute; risultati locali, non confronto con altri compilatori.
Nessuna ottimizzazione introdotta; non esiste una baseline precedente.
Tempo di build, picco di memoria e dimensione del binario non sono benchmark sistematici.

## Ricerca e specifica
Decisioni 012 e 013 precedono il codice e richiamano confronti con linguaggi esistenti.
Il lexer corrisponde al sottoinsieme lessicale della grammatica unica.
Sono conservati gli obiettivi di classi, moduli e librerie; non sono ancora implementati.

## Verifiche non effettuate
Copertura strumentata, campagna cargo-fuzz, parsing, tipi e runtime non disponibili.
Non sono simulati errore di lettura dopo apertura e scrittura su output guasto.
I test non provano l'assenza universale di crash o l'esattezza di tutte le future semantiche.
Nessun commit: la cartella non è ancora un repository Git.
