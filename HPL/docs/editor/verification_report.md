# Verifica dell'estensione HPL 0.6.0

## Controlli funzionali
46 test passati, nessuno fallito o saltato.
Test unitari delle grammatiche eseguiti con TextMate/Oniguruma reale di VS Code.
Test nativi della preview e del controllo dei buffer eseguiti con hplc_self.exe.
La modifica non salvata di un main genera E0215 senza alterare il file su disco.
La correzione non salvata elimina la diagnostica tramite eventi editor simulati.
Gli import non salvati e gli HPLS vengono copiati nella stessa istantanea.
Testata la deduplicazione dei cicli di import e la pulizia delle copie temporanee.
Gli errori HPLC_ERR privi di posizione vengono conservati.
La preview conserva la precedente versione valida dopo una compilazione errata.
Argomenti dei processi strutturati, shell false, timeout e Workspace Trust controllati.

## Prestazioni
I completamenti locali restituiscono array sincroni con zero aperture file nella richiesta.
Il default quickSuggestionsDelay è zero, contro i 10 ms della 0.5.0.
Il check parte dopo 150 ms di pausa; il tempo del compilatore si aggiunge al debounce.
Il test di pubblicazione e correzione degli errori richiede circa 440 ms per due check.
Il dato riguarda un progetto minimo sulla macchina corrente.
Il benchmark precedente del provider è in benchmarks/results/editor/2026_12_20_completion_latency.csv.
Grammatiche invariate, benchmark TextMate non ripetuto.

## Tema
HPL Midnight esteso a pannelli, explorer, tabs, popup e barra di stato.
Contrasto testo/sfondo almeno 4,5 per editor, suggerimenti, sidebar, input, pulsanti e stato.
Controllo visivo della palette mediante tavola di verifica generata dai colori del tema.
La tavola rappresenta i colori configurati, non una cattura reale dell'editor.

## Revisione
Nuovi moduli separati per snapshot, ingresso e gestione del check.
Nessuna nuova dipendenza esterna, nessuna modifica alla sintassi HPL.
Decisione con confronto TypeScript, rust-analyzer e gopls nella 063.
Docs, changelog, manifest e confezionamento aggiornati insieme.
Test Rust e fuzzing del compilatore non ripetuti per questa modifica dell'estensione.
Il test interattivo completo nell'interfaccia reale di VS Code resta da eseguire.
La copertura semantica del self-hosted e la provenienza del sorgente espanso restano limiti.

## Regressione ChatBox 0.6.1
Riprodotto E1402 sul progetto esterno mentre il check diretto risultava CHECK OK.
La copia temporanea ometteva gli import privi di punto e virgola.
Corretto il riconoscimento negli snapshot, nell'indice e nei completamenti.
La stessa copia del progetto esterno produce ora CHECK OK.
Aggiunta fixture autonoma con Chat, Container ChatBox e Rectangle ChatUi.
