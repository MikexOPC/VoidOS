# Panoramica del progetto

## Scopo
Nome: HPL, abbreviazione di Hardware Programming Language; estensione dei sorgenti: .hpl.
Costruire un linguaggio di sistema con compilazione nativa e sicurezza esplicita.
Obiettivi futuri: sistemi operativi, applicazioni desktop e applicazioni web.
Il linguaggio di base è a basso livello; web, GUI e desktop sono supportati da librerie.
Le librerie condividono lo stesso linguaggio senza richiedere una sintassi distinta.
La velocità e la sicurezza sono obiettivi da verificare, non garanzie già ottenute.

## Funzionamento previsto
Il compilatore sarà scritto inizialmente in Rust, con Cargo.
Il percorso iniziale comprende lettura del sorgente, lexer, parser e analisi semantica.
Un interprete dell'AST permetterà di verificare il comportamento prima del backend nativo.
Il backend verrà scelto dopo una decisione documentata e una prova dei requisiti.
Ogni fase definisce input, output, diagnostica, limiti e verifiche.
La diagnostica non dipende dalle altre fasi; le dipendenze non devono essere circolari.
I contratti attuali delle fasi sono documentati; ABI e formati di scambio restano da fissare.

## Stato
2026-10-14: lettore, lexer, parser, AST e comandi lex/parse senza dipendenze esterne.
Disponibile anche check per unicità di main e contesto di break/continue.
Check verifica anche nomi di variabili, scope, duplicati e modifiche a const.
Check rifiuta condizioni e operandi logici di tipo noto non bool; controllo dei tipi parziale.
Check verifica forma e percorsi dei return ordinari; tipi bool e interi verificati.
Check risolve funzioni ordinarie e controlla duplicati e numero degli argomenti nello stesso file.
Controllati tipi di variabili, argomenti, risultati, operatori e intervalli dei letterali nel nucleo.
Disponibile run: interprete limitato con funzioni, cicli e print, senza generazione nativa.
Disponibile ir: rappresentazione tipizzata con binding/chiamate risolti, senza esecuzione.
Disponibile run-ir: secondo esecutore con confronti differenziali rispetto al riferimento AST.
Lo strumento si avvia con hplc; istruzioni in compiler/command_line/overview.md.
Installazione nel PATH esistente: compiler/command_line/installation.md.
Primo programma eseguito: examples/runtime/first_program.hpl, con output verificato.
Stringhe e getline disponibili; esempio interattivo: examples/runtime/interactive_program.hpl.
Conversioni tra interi (int=i32, u8, i16, i32, u32, i64, u64) disponibili, con errore sui risultati non rappresentabili.
Parse_int e parse_<tipo> leggono numeri dal testo; esempio in examples/runtime/numeric_input/age_program.hpl.
Getline(&let nome) aggiorna string e interi; esempio in examples/runtime/typed_input/double_program.hpl.
Estensione VS Code privata in extension/: riconoscimento .hpl, icona e colori, senza analyzer.
Build, test, formatter, Clippy e benchmark iniziale verificati.
Sintassi e semantica sono in discussione con l'utente.
Main e forma delle dichiarazioni di funzione hanno ora alcune regole approvate.
Semplicità della sintassi e conservazione delle basi concordate sono priorità dell'utente.
Interi u8, i16, i32, u32, i64, u64 con int = i32 (035); memoria: direzione 036 precisata nella 037.
Moduli locali con #use e funzioni/struct public disponibili; buffer, struct e array a lunghezza fissa (045) eseguibili con run-ir e grafo.
CFG interna (038, tappe 1-4): conversione, verificatore con disponibilità e durata dei binding, esecutore (solo API Rust).

## Confini
Questo repository riguarda il linguaggio e i suoi strumenti.
Un sistema operativo completo è un progetto distinto che potrà usare il linguaggio.
Python e C++ non sono richiesti nel nucleo iniziale.
LLVM, Cranelift e generazione di C sono opzioni future, non dipendenze attuali.
Assembly per l'avvio di un kernel non è una fase del compilatore.
Stringhe condivise confermate; ownership futura e piano CFG nelle 037/038, senza nuovi costrutti ora.
Concorrenza e unsafe richiedono decisioni proprie; moduli locali: decisione 033.
La separazione proposta delle librerie è core, alloc, std e librerie di applicazione.
Core non presume un OS o allocazioni dinamiche; alloc richiede un allocatore.
Std usa servizi della piattaforma; web e desktop si costruiscono sopra questi livelli.
Nomi e API delle librerie restano proposte da specificare.
Il browser richiederà un target adatto, come WebAssembly, e accesso alle sue API.

## Percorso di lettura
- [Glossario](glossary.md).
- [Roadmap](roadmap.md).
- [Decisione sulle tecnologie](decisions/001_tecnologie_iniziali.md).
- [Discussione delle regole](language_specification/design_discussion.md).
- [Questioni aperte](known_issues.md).

Gli esempi in examples/lexer sono verificati dalla CLI a livello lessicale, non eseguiti.
Gli esempi in examples/parser sono verificati sintatticamente, non eseguiti.
La grammatica lessicale è in language_specification/lexical/grammar.ebnf.
Per avvio e limiti consultare [compilatore](compiler/overview.md).
Contratto dell'IR: [rappresentazione intermedia](intermediate_representation/overview.md).
