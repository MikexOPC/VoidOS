# Verifica dei primi controlli semantici

## Scopo e funzionamento
Consegna del 2026-10-14: controllo di main e contesto dei cicli, non analisi completa dei tipi.
Visita iterativa dell'AST fidato prodotto dal parser, nessuna esecuzione del sorgente.

## Verifiche
64 test superati; formatter e Clippy con -D warnings superati.
Messaggi E0201-E0203 verificati esattamente, con posizione della seconda definizione di main.
Verificati cicli annidati, rami if, funzioni separate, limite di errori e diagnostica sintattica.
Due nuovi test end-to-end del comando check; nessuna nuova dipendenza o unsafe.
Decisione 016 documenta confronto Rust, Go e C++ prima dell'implementazione.
Docs, specifica della regola, catalogo e changelog aggiornati.

## Prestazioni e limiti
Benchmark semantico confronta parse e check sugli stessi sorgenti, 50 ripetizioni.
Risultati: benchmarks/results/2026_10_14_initial_semantic.csv e 2026_10_14_semantic_repeat.csv.
Su 180015 byte, parse misura prima 522981 e poi 412812 microsecondi con lo stesso binario.
La baseline precedente era 438588: aumento iniziale 19%, non riprodotto nel secondo campione.
La variazione fra campioni giustifica il superamento iniziale; nessuna ottimizzazione introdotta.
Nel secondo campione check misura 430837 microsecondi, circa 4.4% oltre parse nello stesso processo.
Non è misurato il picco di memoria; copertura strumentata e cargo-fuzz non eseguiti.
Tipi, const, risoluzione dei nomi e percorsi return non verificati da check.
Nessuna garanzia di eseguibilità viene dedotta dal successo dei controlli iniziali.
