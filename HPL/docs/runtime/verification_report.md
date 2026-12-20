# Verifica del primo programma eseguibile

## Risultati
Intervento del 2026-10-15: regole approvate nella decisione 023 prima del codice.
204 test superati; primo programma HPL eseguito dalla CLI con output esatto a file di riferimento.
Cargo fmt --check e Clippy --all-targets -D warnings superati.
Verificati funzioni, ricorsione, valutazione sinistra/destra, scope, globali, cicli e ritorni.
Verificati cortocircuito, continue/aggiornamento del for, break interno e ripristino degli scope.
Verificati overflow i16/i64, divisione verso zero, divisione per zero e relativi intervalli.
Verificati formati, escape, UTF-8, assenza di newline implicita e output prima di errore runtime.
Verificate quote di azioni, chiamate, binding, valori, azioni pendenti e output; espressione da 10000 termini.
Messaggi/suggerimenti E0301-E0305 ed E0401-E0408 confrontati esattamente col catalogo.
Errori statici e funzionalità non supportate impediscono l'avvio del programma.

## Prestazioni
Misure release salvate in benchmarks/results/first_runtime/.
Nuovo benchmark, 10 ripetizioni: 100/1000/10000 iterazioni HPL, run 1048/4677/46171 microsecondi.
Analisi separata 411/5797/159 microsecondi: rumore evidente, nessun confronto assoluto tra singoli campioni.
Run include analisi, preparazione ed esecuzione; l'output della somma è verificato a ogni ripetizione.
Benchmark semantico invariato: 8055/222482/1635917 contro 6973/88316/921554 precedenti.
Anche parse invariato varia da 5148/48573/522689 a 4560/83034/854097 microsecondi.
Variazioni oltre 10% registrate; accettato costo della nuova verifica statica dei formati.
Non si dimostra assenza di regressione né si attribuisce tutto il delta a print.
Nessuna ottimizzazione o benchmark precedente dell'esecuzione; picco di memoria non misurato.
Analisi O(n log n); runtime proporzionale alle azioni e alle ricerche negli scope, entro le quote.

## Revisione e limiti
Qualità: nomi, separatori, limiti strutturali, duplicazione e codice morto riesaminati.
Velocità: nessuna ricorsione dell'host; piani di formato preparati una volta per esecuzione.
Errori: codici, messaggi, suggerimenti e posizioni verificati nei casi descritti.
Sicurezza: contatori prima della crescita; aritmetica controllata; nessun unsafe o nuova dipendenza.
Specifica: applicate regole approvate; run rifiuta le funzionalità ancora differite.
Manutenibilità: docs, glossario, changelog, API ed esempi aggiornati; check_source compatibile.
Ricerca: Lua/JVM/Python per esecuzione e C/Rust/Python per output, fonti nella decisione 023.
Restano conversioni, stringhe generali, getline, input interattivo, altri tipi e generazione nativa.
Non eseguiti copertura strumentata, cargo-fuzz, simulazioni di errore di scrittura e misure RSS.
Non si certifica copertura di ogni ramo, sandbox di processo o sicurezza universale.
Estensione successiva: [stringhe e input](input_output/verification_report.md), 239 test complessivi.
