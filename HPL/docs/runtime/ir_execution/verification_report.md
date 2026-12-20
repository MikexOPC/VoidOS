# Verifica dell'esecutore IR

## Scopo e ambiente
2026-10-15, Windows x64, Rust/Cargo 1.98.1, comandi offline.
Decisione 031: secondo esecutore per verificare il lowering, senza cambiare HPL.

## Modifiche
Runtime/ir_execution: stato, frame, binding a ID, azioni, controllo del flusso e valutazione.
API execute_ir_source e execute_ir_source_with_io, configurazione IrExecutionLimits.
CLI run-ir in command_line/ir_running.rs; help aggiornato, run mantiene il riferimento AST.
InputRequest/OutputRequest spostati in runtime/input_output e condivisi dai due motori.
L'adattatore AST mantiene controlli e semantica dell'input con tipi primitivi IR alla frontiera.
Parse_decoded_format nel crate permette di usare costanti IR senza decodificare due volte gli escape.
Esempio: examples/ir_execution/interactive_double.hpl, input 12 e output Numero? Doppio: 24.
Fixture e test in tests/end_to_end/ir_execution e tests/runtime/ir_execution.
Benchmark engine_throughput e CSV in benchmarks/results/ir_execution.
Aggiornati docs delle aree, glossario, indici, roadmap, questioni aperte e changelog.

## Test e confronto
395 test complessivi superati: 36 nuovi, di cui tre test interni sull'atomicità dell'input.
Formatter, Clippy all-targets con -D warnings e vincoli strutturali controllati.
Build release verificata: run e run-ir sull'esempio producono lo stesso output golden con input 12.
Confrontati output raccolto, byte scritti, diagnostica completa con span e byte di input consumati.
CLI confrontata anche per exit code e stderr completo sullo stesso file.
Verificati esempi precedenti, ricorsione, scope, shadowing, globali e ordine degli argomenti.
Controllati if/else, while/for, continue con aggiornamento, break annidati e return dai cicli.
Controllati cortocircuito, overflow, divisione intera, conversioni e confronti UTF-8.
Generati 140 programmi aritmetici con valori/operazioni ai bordi, confrontati fra motori.
Limite azioni confrontato per 150 soglie; quote di binding/valori/azioni pendenti/chiamate per 16 soglie.
Quote di testo/riga/output confrontate per 14 soglie, inclusi terminatori CRLF e vecchio/nuovo testo.
Verificati EOF, riga vuota, UTF-8 invalido, formato/intervallo e globali non inizializzati.
Canali fallibili controllano prompt prima della lettura, E0503/E0505 e quota ricontrollata nell'host.
I test interni ispezionano il binding dopo errori: valore precedente conservato e testo temporaneo rilasciato.
Limite dei valori verificato prima di leggere ulteriore input o modificare la destinazione.
Confrontati 10000 operandi piatti e ricorsione al limite, senza ricorsione dell'host.
Errori statici e limite del lowering impediscono effetti; nessuna IR arbitraria ammessa dall'API pubblica.

## Prestazioni
Tre campioni, dieci ripetizioni, pipeline complete incluse compilazione e distruzione.
Le mediane CPU AST/IR, 100/1000/10000 iterazioni: 1086/938, 7104/5785, 70061/55940 us.
Le mediane input AST/IR: 671/487, 4895/3545, 53926/36860 us.
Su questi carichi il motore IR risulta più rapido; nessuna garanzia su altri programmi o piattaforme.
Prima base del nuovo motore: nessuna passata di ottimizzazione aggiunta o prestazione universale promessa.
Runtime di riferimento prima: 390/2666/26453 us mediani; dopo: 400/2680/26037 us.
Le mediane run restano entro il 10%; un campione da 10000 è 36441 us, +37,8%.
Check breve da 100 iterazioni: mediana 192 -> 212 us, +10,4%, ossia 2 us per controllo.
I superamenti sono conservati nei CSV e motivati da misure brevi e variabilità già nota.
Non è isolata una regressione causale; prima di attribuirla serve un ambiente statistico controllato.
Ricerca dei binding O(log b) nel frame corrente; nessuna ricerca dei nomi o scansione dell'AST.
Memoria proporzionale a frame, binding vivi, valori e azioni, tutti entro i limiti logici.
Lettura, parsing numerico, confronto stringhe e scrittura restano lineari nei byte coinvolti.

## Revisione AGENTS.md
- Qualità: nomi, separatori e limiti di file/funzioni/cartelle verificati; nessun TODO o dipendenza nuova.
- Velocità: confronto sopra; nessuna ottimizzazione non misurata e nessuna cache che alteri le quote.
- Errori: codici runtime esistenti, testo e span confrontati; errori del lowering conservati separatamente.
- Sicurezza: azioni/frame espliciti, quote prima delle scritture, input ostili verificati, niente unsafe.
- Specifica: decisione e contratto scritti prima del codice; grammatica e semantica HPL invariate.
- Manutenibilità: due motori indipendenti sul controllo, primitivi I/O condivisi, docs/test aggiornati.
- Ricerca: Miri, CPython e Lua confrontati con fonti primarie nella decisione 031.

## Confini
I primitivi condivisi riducono la capacità dei test differenziali di rilevarne errori comuni.
La suite non prova equivalenza per tutti i programmi e input; niente prova formale o cargo-fuzz.
Copertura strumentata, RSS, altre piattaforme e codice nativo non verificati.
Rami difensivi per stati interni invalidi non sono tutti raggiunti dai test.
E0701/E0702 sono specifici della pipeline IR e possono precedere i controlli runtime AST.
Nessun repository Git inizializzato: nessun commit creato.
