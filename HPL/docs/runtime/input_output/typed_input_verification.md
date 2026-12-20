# Verifica dell'input con destinazione

## Scopo e ambiente
2026-10-15, Windows x64, Rust/Cargo 1.98.1, build offline.
Decisione 029 e regole TINPUT-001..011; nessuna nuova dipendenza.
Contratto: [input modificabile](typed_input.md).

## Modifiche
Lexer: simbolo & distinto da &&; AST: argomento MutableAccess(nome).
Parser: argomenti modificabili senza introdurre espressioni riferimento generali.
Analisi: contesto, destinazione, const, tipi supportati, void e suggerimenti.
Runtime: risoluzione esclusiva del binding, lettura temporanea, validazione, scrittura unica.
Diagnostica: E0115, E0221-E0223, messaggi e suggerimenti nel catalogo.
Esempio e fixture: examples/runtime/typed_input e tests/end_to_end/typed_input.
Test: tests/runtime/typed_input e test interni in execution/calls/typed_input_tests.
Benchmark: benchmarks/input_output/typed_input_throughput.rs, registrato in Cargo.toml.
Aggiornati grammatica, glossario, panoramiche, roadmap, questioni aperte e changelog.

## Test
322 test Rust superati, 36 aggiunti rispetto ai 286 precedenti.
Cargo fmt --check e Clippy --all-targets -D warnings superati; build release aggiornata.
Eseguibile release verificato anche direttamente con input e output dell'esempio.
Casi: i16/i64 ai limiti, string UTF-8, righe vuote, CRLF, ultima riga senza terminatore.
Verificati scope, shadowing, globali, parametri per valore e ripetizione dell'accesso.
Rifiutati const, nomi assenti, tipi non supportati, arità e uso fuori da getline.
Verificati messaggi esatti dei quattro nuovi codici, intervalli, riga e colonna.
Check non legge input; errori statici e chiamate void non producono effetti runtime.
Errori di formato/intervallo distinti, formato prioritario, output precedente conservato.
Test interni ispezionano il binding dopo errori: valore precedente conservato.
Verificati quote del testo temporaneo, coesistenza vecchio/nuovo, rilascio e stack valori.
Simulati canale fallibile e canale che viola la quota; controllo prima della scrittura.
Verificati prompt prima della lettura e globale non inizializzato prima del consumo di input.
Input mutati, NUL, commento incompleto e molti nodi verificano progresso e limiti del parser.
CLI run/check verificati con esempio, output atteso e input valido/invalido/EOF.

## Prestazioni
CSV prima/dopo: benchmarks/results/typed_input/, tutti i campioni conservati.
Dieci esecuzioni per misura; 100/1000/10000 iterazioni, parsing e analisi inclusi in run.
Existing_samples e typed_samples conservano gli stadi initial/pre_shared, prima del lettore condiviso.
Shared_reader_samples registra i tre campioni della versione finale, dopo la revisione.
Runtime precedente, microsecondi prima: 545/2794/28224; mediane finali: 395/2662/25394.
Input numerico precedente: 1112/4702/46629; mediane finali: 857/4840/45677.
La mediana della maggiore variazione positiva di run è +2,9% sull'input da 1000.
Un campione finale dell'input da 10000 è +21,1%, gli altri due sono sotto il riferimento.
Prima del lettore condiviso, il ciclo da 1000 aveva un singolo campione a +21,8%.
Questi superamenti sono registrati: misure brevi su host condiviso e campioni variabili.
Non dimostrano una regressione stabile né escludono costi aggiuntivi; niente promessa di velocità.
Il problema di variabilità già documentato resta aperto, richiede misure statistiche isolate.
Getline con destinazione, mediane: 739/4835/46026 us; forma per valore: 678/5464/53903 us.
Sono alternative con sorgenti diversi: il confronto non prova un'ottimizzazione del compilatore.
Le misure crescono circa linearmente con le righe; costi dettagliati nel contratto.

## Revisione richiesta da AGENTS.md
- Qualità: separatori, nomi e limiti di file/funzioni/cartelle controllati; formatter applicato.
- Velocità: benchmark confrontati, campioni oltre il 10% motivati sopra; nessuna ottimizzazione.
- Errori: codici, testo, suggerimenti e posizioni testati; nessun errore ignorato.
- Sicurezza: quote, atomicità della scrittura, input ostili e assenza di unsafe controllati.
- Specifica: grammatica e regole approvate aggiornate prima del codice.
- Manutenibilità: flusso delle dipendenze conservato, docs/test/changelog aggiornati.
- Ricerca: Rust, Go e Zig confrontati con fonti primarie nella decisione 029.

## Non verificato
Copertura strumentata di ogni ramo, cargo-fuzz, memoria RSS, altre piattaforme e backend nativo.
I rami difensivi per AST interni non validi non sono tutti raggiunti dai test.
La proprietà di sicurezza per ogni input possibile non è dimostrata.
L'estensione VS Code e il suo pacchetto non sono cambiati né riverificati in questo intervento.
Nessun repository Git inizializzato: nessun commit creato.
