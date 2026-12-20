# 001: tecnologie iniziali

Stato: adottata per la fase iniziale; backend non scelto.
Data: 2026-10-14.

## Contesto
Serve un'implementazione robusta e verificabile di un linguaggio di sistema.
L'utente ha accettato di partire in Rust e rimandare dipendenze non necessarie.
La decisione riguarda il compilatore, non il modello della memoria del linguaggio.

## Confronto studiato
Rust usa ownership e borrowing per garantire sicurezza della memoria senza GC.
Motivo documentato: garantire sicurezza senza un garbage collector.
Costo progettuale: progettare le durate dei riferimenti nel compilatore.
Go usa un garbage collector per gestire la memoria.
Motivo documentato nelle FAQ: semplificare la gestione della memoria e l'uso del linguaggio.
Costo progettuale per noi: minor controllo sul recupero della memoria.
Zig espone allocatori e gestione esplicita delle risorse.
Motivo documentato: controllo esplicito delle allocazioni, senza allocatore implicito.
Costo progettuale per noi: maggior responsabilità sulla durata delle risorse.
Questi costi sono valutazioni del progetto, non risultati di nostri benchmark.
Non abbiamo verificato rimpianti ufficiali su queste scelte: non ne attribuiamo.

## Decisione
Scrivere il nucleo e i test iniziali in Rust con Cargo.
Non aggiungere C++ soltanto per collegare LLVM.
Non richiedere Python; valutarlo solo per report o automazioni concrete.
Rimandare LLVM, Inkwell, Cranelift e altre librerie a decisioni dedicate.
Usare inizialmente un interprete dell'AST per verificare la semantica approvata.
Non introdurre una VM a bytecode senza un'esigenza misurabile.
Separare l'assembly di un kernel dalla costruzione del compilatore.

## Conseguenze
Problema risolto: evitare complessità di integrazione prima del primo programma eseguibile.
Beneficiari: chi sviluppa, verifica e mantiene il compilatore.
Costo: apprendimento di Rust e implementazione dell'esecutore di verifica.
Reversibilità: strumenti opzionali si aggiungono dopo; riscrivere il nucleo costa progressivamente.
Rust non garantisce automaticamente la sicurezza dei programmi nel nuovo linguaggio.
Inkwell richiede LLVM e una combinazione di versioni supportata.
Il backend sarà confrontato anche rispetto ai requisiti freestanding e ai target.
Nessuna dipendenza esterna è autorizzata automaticamente da questo documento.

## Fonti consultate
- [Rust: ownership](https://doc.rust-lang.org/book/ch04-00-understanding-ownership.html).
- [Go: FAQ](https://go.dev/doc/faq).
- [Zig: gestione della memoria](https://ziglang.org/documentation/master/#Memory).
- [LLVM: tutorial del frontend](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/index.html).
- [Inkwell: requisiti e interfaccia](https://github.com/TheDan64/inkwell).
- [Cranelift: obiettivi](https://cranelift.dev/).

## Confini delle verifiche
Nessun benchmark comparativo, controllo vulnerabilità delle dipendenze o build effettuato.
Le fonti su Zig master e sui progetti non fissano una versione da usare.
