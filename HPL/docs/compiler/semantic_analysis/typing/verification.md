# Verifica del nucleo dei tipi

## Risultati
Intervento del 2026-10-15, regole approvate prima del codice nella decisione 022.
165 test passati, inclusi messaggi/suggerimenti e posizioni esatte E0215-E0218.
Verificati inizializzatori, riassegnazioni, argomenti, risultati, operatori e shadowing.
Verificati minimo/massimo i16/i64, valori appena fuori intervallo e letterale di 10000 cifre.
Verificati contesto di parametro/risultato/operando e assenza di promozioni implicite delle variabili.
Verificati void come valore, ricorsione tipata e soppressione di errori a cascata.
Fixture CLI valida/non valida; conservati test di input mutati e lunghe espressioni.
Cargo fmt --check e Clippy --all-targets -D warnings superati.
Nessuna dipendenza o unsafe; AST e API pubbliche invariati.

## Prestazioni
Benchmark release invariati, 50 ripetizioni; risultati in benchmarks/results/primitive_types/.
Chiamate 100/1000/5000: 94505/431484/1194397 contro 27972/330053/2047635 precedenti.
Primi due carichi peggiorano di circa 238%/31%; il maggiore migliora, senza ottimizzazioni introdotte.
Funzioni: 12692/125844/697331 contro 20508/255370/1508819 microsecondi.
Semantica: 6973/88316/921554 contro 14496/224214/1439749 microsecondi.
Il parser invariato scende da 7189/101673/1130376 a 5148/48573/522689 microsecondi.
Misure variabili: non isolano il costo della nuova verifica e non dimostrano un miglioramento stabile.
Gli aumenti oltre 10% sono accettati per la verifica obbligatoria approvata; nessuna ottimizzazione.
Due visite iterative per espressione e tabelle limitate ai nodi; O(n log n) tempo, O(n) spazio.
Firme condivise senza copie; picco di memoria non misurato.

## Revisione e limiti
Qualità: nomi, separatori e limiti di funzioni/file/cartelle verificati; nessun codice morto aggiunto.
Velocità: visite lineari aggiuntive, nessuna scansione ripetuta di sottoalberi per inferire ogni operando.
Errori: nuovi codici nel catalogo, messaggi e intervalli testati; errori interni non esposti.
Sicurezza: parsing numerico controllato, nessuna aritmetica del programma eseguita nel compilatore.
Specifica: applicate regole approvate; gli altri tipi non sono dichiarati completi.
Manutenibilità: docs, glossario, changelog, esempi e test aggiornati; dipendenze invariate.
Ricerca: Rust, Go e Zig con fonti ufficiali nella decisione 022.
Non verificati altri tipi, conversioni, print, ABI, esecuzione, overflow delle operazioni o divisione per zero.
Copertura strumentata e cargo-fuzz non eseguiti; non certificata copertura di tutti i rami.
