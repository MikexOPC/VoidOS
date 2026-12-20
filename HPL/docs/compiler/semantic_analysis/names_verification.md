# Verifica della risoluzione delle variabili

## Scopo e risultati
Intervento del 2026-10-14: scope approvati, risoluzione e mutabilità dei binding.
73 test superati; formatter e Clippy -D warnings superati.
Nuovi messaggi E0204-E0206 verificati esattamente; fixture CLI per const invalido.
Verificati shadowing, parametri, globali, inizializzatori e uscita da blocchi e for.
La visita è iterativa; tabelle ordinate evitano ricerche quadratiche sui duplicati.
Decisione 017 confronta Rust, Go e Lua; nessuna dipendenza aggiunta.

## Prestazioni
Benchmark release con nomi distinti; vecchi sorgenti con nomi duplicati ora sono invalidi.
50 ripetizioni, confronto parse/check nello stesso processo.
2005 byte: 4171/6271 microsecondi; 20905: 43240/71812; 218905: 488988/780083.
Misure in benchmarks/results/2026_10_14_variable_names.csv.
Costo aggiuntivo atteso per controlli nuovi; i carichi precedenti non sono direttamente confrontabili.
Nessuna ottimizzazione introdotta; memoria massima non misurata.

## Limiti
Tipi, return, funzioni chiamate, import e warning di valore inutilizzato restano da implementare.
Copertura strumentata e cargo-fuzz non eseguiti; non simulati errori di scrittura.
Il successo di check non certifica ancora l'intero linguaggio.
