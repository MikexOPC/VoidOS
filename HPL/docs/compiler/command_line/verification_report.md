# Verifica del comando hplc

## Risultati
2026-10-15: 205 test superati, Cargo fmt --check e Clippy --all-targets -D warnings verdi.
Creato target/release/hplc.exe con cargo build --release --offline --bin hplc.
Eseguiti direttamente --version, run e check sul primo programma HPL.
Verificati nome nell'aiuto, versione esatta, argomenti errati e rifiuto di build.
Il programma produce Ciao da HPL, risultato 42 e tre passi, come nel file di riferimento.

## Benchmark
Runtime_throughput invariato, 10 ripetizioni; misure in microsecondi.
Prima: run 307/2047/18853 per 100/1000/10000 iterazioni.
Dopo: run 313/2114/21337; analisi 232/133/90 contro 167/117/83.
Risultati conservati in benchmarks/results/command_line/2026_10_15_runtime.csv.
Il campione più grande cresce del 13,2%; non dimostra stabilità prestazionale.
Variazione accettata per questa rinomina: nessuna modifica al runtime o agli algoritmi.
Le misure dopo la modifica sono state raccolte insieme a Clippy e fmt, con carico diverso.
Non si attribuisce il delta al nome del binario e non si dichiara un'ottimizzazione.

## Revisione
Qualità: nomi e separatori delle funzioni modificate controllati, nessun codice morto aggiunto.
Verificati limiti di righe dei file e numero di file per cartella in src, tests e docs.
Velocità: nessun cambiamento agli algoritmi o alle allocazioni; confronto sopra.
Errori: messaggi esistenti conservati, errore di argomenti verificato esattamente.
Sicurezza: suite sui limiti esistente superata, nessun unsafe o dipendenza aggiunta.
Specifica: nessuna modifica al linguaggio; build non disponibile e dichiarato nell'aiuto.
Manutenibilità: test CLI, configurazione Cargo, overview e changelog aggiornati insieme.
Ricerca: semplice rinomina approvata dall'utente, nessuna nuova feature non banale.

## Confini
Rapporto storico della CLI: PATH non modificato in questa fase.
Installazione locale successiva verificata: [procedura ed esiti](installation.md).
Non verificati altri sistemi operativi, copertura strumentata o nuovo fuzzing.
Nessuna generazione di eseguibili HPL o nuova garanzia sulla memoria.
