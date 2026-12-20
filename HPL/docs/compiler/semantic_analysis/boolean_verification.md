# Verifica del controllo booleano

## Cosa verifica
Intervento del 2026-10-14: condizioni e operandi logici bool per categorie note.
86 test superati; messaggi E0207-E0208 esatti, posizioni di condizione e operando verificate.
Fixture CLI valida e non valida; parametri, globali, shadowing e soppressione delle cascate.
Verificati limite degli errori e condizione con 10000 termini, senza ricorsione nella visita.
Verificati 200 sorgenti con condizioni mutate deterministiche, anche con caratteri nulli.
Formatter e Clippy con -D warnings superati; nessuna dipendenza o unsafe introdotti.
Decisione 018 confronta Rust, Go e Lua; visita iterativa con categorie in tabella AST.

## Prestazioni e complessità
Benchmark release invariato, 50 ripetizioni, stessi sorgenti della decisione 017.
Risultati in benchmarks/results/boolean_conditions/2026_10_14_semantic.csv.
Tempi check precedenti/nuovi in microsecondi:
2005 byte: 6271/7042 (+12,3%); 20905: 71812/79034 (+10,1%).
218905 byte: 780083/791320 (+1,4%).
Parse varia da 4171/43240/488988 a 4321/55799/425008, pur essendo invariato.
Le misure risentono di variabilità; non dimostrano un peggioramento uniforme.
Gli aumenti oltre 10% sono accettati per i nuovi controlli e la tabella limitata per nodo.
Nessuna ottimizzazione introdotta: O(n log n) tempo, O(n) memoria; picco non misurato.

## Cosa non verifica
Non certifica aritmetica, assegnazioni, confronti compatibili, intervalli, firme o return.
Chiamate e nomi di tipo non classificati restano non verificabili.
Copertura strumentata e cargo-fuzz non eseguiti; non dimostrata sicurezza del runtime.
Il risultato positivo di check indica soltanto superamento dei controlli implementati.

## Revisione
Qualità: nomi, separatori, dimensioni e struttura verificati; nessun codice morto aggiunto.
Velocità: visita e tabella limitate dai nodi; confronto benchmark registrato sopra.
Errori: codici, messaggi e intervalli testati; nessun panic nei campioni verificati.
Sicurezza: limiti ereditati dal parser, visita iterativa, nessun unsafe o conversione numerica.
Specifica: applicate regole approvate; nessuna nuova sintassi, nessun programma eseguito.
Manutenibilità: dipendenze invariate, docs, glossario, changelog e test aggiornati.
Ricerca: decisione 018 con tre linguaggi e fonti ufficiali verificate.
Copertura dei singoli rami non misurata; il rapporto non certifica copertura completa.
