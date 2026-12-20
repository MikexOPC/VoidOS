# Verifica della prima IR

## Scopo e ambiente
2026-10-15, Windows x64, Rust/Cargo 1.98.1, comandi offline.
Decisione 030: IR tipizzata strutturata e comando diagnostico, senza nuova semantica HPL.

## File e contratti
Nuovo modulo src/intermediate_representation: modello, dump e lowering separati.
Lowering suddiviso in stato, scope, programma, classificazione, espressioni, istruzioni e supporto.
Nuova API lower_source(source, ParseLimits, LoweringLimits), risultato posseduto e senza AST.
Nuovo comando in src/command_line/lowering.rs, esportazione in lib.rs e collegamento in main.rs.
Diagnostica in diagnostics/kinds/intermediate_representation, collegata al catalogo esistente.
Test in tests/intermediate_representation; fixture in tests/end_to_end/intermediate_representation.
Esempio: examples/intermediate_representation/function_sum.hpl.
Benchmark: benchmarks/intermediate_representation/lowering_throughput.rs e registrazione Cargo.
Aggiornati panoramiche, glossario, roadmap, questioni aperte, changelog e decisioni.

## Correttezza e robustezza
359 test complessivi superati, 37 nuovi; formatter e Clippy all-targets senza avvisi.
Build release verificata: ir coincide con il golden e run sull'esempio stampa Risultato: 42.
Costanti i16/i64 e minimi firmati verificati, senza rappresentazioni positive fuori tipo.
Verificati stringhe decodificate, bool, confronti, negazione e aritmetica controllata.
Operandi logici restano distinti con operatori ShortCircuitAnd/Or; non si eseguono qui.
ID verificati su shadowing, inizializzatori esterni, parametri, assegnazioni e input modificabile.
Verificate chiamate anticipate/ricorsive, tutte le API del nucleo e risultati void.
Verificati for completi, scope del ciclo, break/continue annidati, if/else e codice irraggiungibile.
Controlli strutturali dei test verificano indici, tipi, chiamate e bersagli dei cicli nei programmi prodotti.
La libreria senza main e la libreria vuota sono rappresentabili.
Quote testate fino al confine esatto; nessuna IR parziale restituita in caso di errore.
E0701/E0702 hanno messaggi esatti testati; posizioni e cap della diagnostica verificati.
Errori statici precedenti conservati; dump ripetuti deterministici e indipendenti dal sorgente originale.
Test con 10000 operandi, 5000 variabili, frammenti mutati e NUL; nessuna ricorsione nell'abbassamento.
CLI verificata contro dump golden; sorgente con input, print e divisione per zero non viene eseguito.
Guasti di scrittura del dump propagati al chiamante.

## Prestazioni
CSV: benchmarks/results/intermediate_representation/, tre campioni, dieci ripetizioni ciascuno.
Prima base IR, senza versione precedente della fase: confronto con analisi sullo stesso sorgente.
Mediane in us, 100/1000/5000 binding: analisi 1582/16588/80567, intera traduzione 2265/26047/130866.
Dump verso Vec osservabile: 1501/16834/88579 us; include formattazione, allocazione e distruzione.
I controlli asseriscono 302/3002/15002 nodi prodotti; crescita circa lineare nei carichi misurati.
Costo dichiarato O(n log n) con tabelle ordinate e profondità limitata, memoria O(n + byte sorgente).
Runtime preesistente, mediane prima: 395/2662/25394 us; dopo: 390/2666/26453 us.
Le mediane di run restano entro il 10%; un primo campione da 10000 è +16,7%.
Check da 100 iterazioni passa da 174 a 192 us mediani (+10,3%, 1,8 us per controllo).
Il codice di analisi/runtime è invariato: le misure brevi e variabili non isolano una causa.
Questi superamenti sono registrati, non trattati come miglioramenti; nessuna ottimizzazione aggiunta.
La soglia è motivata dal costo assoluto minimo del check breve e dalla variabilità già nota.
Resta necessario un benchmark statistico isolato prima di attribuire una regressione al nuovo modulo.

## Revisione AGENTS.md
- Qualità: nomi, separatori e limiti strutturali controllati; nessun codice commentato o dipendenza nuova.
- Velocità: misure e confronto sopra; copie limitate ai dati posseduti del nuovo contratto.
- Errori: codici, suggerimenti, intervalli e limite verificati; nessun errore silenziato.
- Sicurezza: iterazioni limitate dalle arene, quote prima degli inserimenti, niente unsafe.
- Specifica: ricerca e contratto scritti prima del codice; grammatica HPL invariata.
- Manutenibilità: IR dipende dalle fasi precedenti, nessuna dipendenza dal runtime; docs/test aggiornati.
- Ricerca: Rust, Go e LLVM confrontati nella decisione 030, con fonti primarie verificate.

## Confini delle verifiche
Alla fase 030 mancava l'esecutore; il confronto successivo è in ../runtime/ir_execution/overview.md.
Copertura di tutti i rami non misurata; rami difensivi interni non tutti raggiunti dai test.
Nessuna campagna cargo-fuzz, misura RSS, verifica su altre piattaforme o generazione nativa.
Il dump è sperimentale; nessuna compatibilità di formato o ABI promessa.
