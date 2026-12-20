# 030: prima IR tipizzata e strutturata

## Contesto
Il nucleo viene analizzato ed eseguito sull'AST, con test e benchmark disponibili.
Serve un contratto indipendente dal parser per preparare la futura generazione di codice.
Beneficiari: sviluppo del backend, ispezione dei programmi e test del compilatore.
Modifica architetturale dichiarata prima del codice: fase intermediate_representation dopo l'analisi.
Nuova API Rust lower_source e comando diagnostico hplc ir; nessuna modifica a HPL.

## Confronto verificato il 2026-10-15
Rust usa HIR con identificatori risolti e MIR con tipi espliciti e grafo del controllo.
La separazione consente analisi e trasformazioni a livelli distinti; aumenta i contratti da mantenere.
Go passa da una IR ad alto livello a SSA, poi abbassa operazioni verso il target.
L'IR ad alto livello conserva più informazioni del linguaggio; SSA serve alle ottimizzazioni.
Il costo è mantenere più rappresentazioni e distinguere trasformazioni indipendenti dal target.
LLVM IR usa valori SSA e blocchi di base, con istruzioni adatte a molte architetture.
È adatto alla generazione, ma poison/undefined behavior impongono cautele per la semantica HPL.
Usarlo direttamente ora richiederebbe già gestione dei trap e scelta delle API LLVM.
I costi sono valutazioni per HPL; non vengono attribuiti rimpianti storici agli autori.

## Decisione
Prima IR strutturata, di livello alto: blocchi, if, while e for conservati.
Tipi bool/i16/i64/string/void espliciti; nomi sostituiti da ID di binding e funzioni.
Costanti numeriche convertite e stringhe decodificate, con intervalli di sorgente conservati.
Operatori e API predefinite sono enum, senza interpretare nomi testuali nel futuro backend.
Break/continue identificano il ciclo bersaglio; scope e proprietà del binding sono conservati.
La negazione di un letterale produce la costante firmata, compresi i minimi i16/i64.
&& e || conservano operandi distinti e significato a cortocircuito.
Getline con destinazione mantiene l'accesso modificabile come argomento dedicato.
L'IR non esegue input, funzioni, operazioni aritmetiche o parsing numerico a compilazione.
Il comando ir stampa un dump sperimentale deterministico, non un formato serializzato stabile.
Run continua a usare l'interprete AST: il confronto fra due esecutori richiede la fase seguente.

## Costo e reversibilità
Nuovi tipi, abbassamento iterativo, risoluzione degli ID, stampa e test; nessuna dipendenza.
Non implementare CFG/SSA ora evita di aggiungere un backend a metà.
L'IR è interna e sperimentale, modificabile prima dell'adozione di un formato pubblico stabile.
Non sostituisce l'AST con una copia: elimina nomi operativi, lessico e inferenza dal contratto.
Una successiva IR di blocchi potrà partire da questa senza accedere ai dettagli del parser.
Limiti configurabili sul numero di nodi generati, oltre ai limiti di sorgente e parser.
Fallimenti di abbassamento non restituiscono IR parziali utilizzabili.

## Fonti primarie
- [Rust HIR](https://rustc-dev-guide.rust-lang.org/hir.html).
- [Rust MIR](https://rustc-dev-guide.rust-lang.org/mir/index.html).
- [Go: compiler phases](https://go.dev/src/cmd/compile/README).
- [LLVM language reference](https://llvm.org/docs/LangRef.html).

## Confini
Nessuna generazione nativa, ottimizzazione o garanzia ABI introdotta.
LLVM, Cranelift e generazione C restano alternative da confrontare prima del backend.
