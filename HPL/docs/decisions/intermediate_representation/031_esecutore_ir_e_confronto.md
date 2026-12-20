# 031: esecutore IR e confronto con l'AST

## Contesto
La decisione 030 introduce una IR tipizzata strutturata, ancora senza esecutore.
Serve controllarne concretamente semantica, ordine degli effetti e limiti prima del backend.
Beneficiari: sviluppo del compilatore e autori di programmi del nucleo HPL.
Architettura dichiarata prima del codice: secondo esecutore sotto runtime/ir_execution.
API execute_ir_source e execute_ir_source_with_io; CLI run-ir, con run ancora sull'AST.
Nessuna nuova sintassi HPL, dipendenza o gestione degli errori del linguaggio.

## Confronto verificato
Rust Miri interpreta il programma e controlla proprietà di sicurezza; non prova tutti i comportamenti.
La rappresentazione del compilatore permette controlli ricchi, con costo e API di piattaforma limitate.
CPython usa un ciclo di interpretazione con frame e stack per eseguire istruzioni bytecode.
Il dispatch esplicito separa chiamate del programma e stack dell'host; la VM resta complessa.
Lua esegue opcode tramite frame, registri e contatore di programma nel suo interprete.
Il bytecode consente un motore compatto, ma introdurlo ora aggiungerebbe un'altra traduzione HPL.
Non sono documentati rimpianti degli autori nelle fonti consultate; non vengono inventati.

## Decisione
Interpretare direttamente l'IR strutturata con stack espliciti di azioni, valori e frame.
Usare gli ID dei binding e delle funzioni, senza ricerca dei nomi o consultazione dell'AST.
Ogni chiamata ricorsiva possiede una tabella di binding distinta, limitata dai binding vivi.
Conservare valutazione da sinistra a destra, cortocircuito, pulizia scope e bersagli dei cicli.
L'IR incorpora le costanti negative; una loro valutazione conta come nell'interprete AST.
Condividere valori string, quote di testo, canali e scrittura/lettura per preservare gli stessi contratti.
I due motori mantengono dispatch, risoluzione dei binding e controllo del flusso indipendenti.
Il parser del formato opera anche sul testo già decodificato, evitando una seconda decodifica.
Nessun programma può fornire direttamente una IR arbitraria all'API di esecuzione pubblica.
IrExecutionLimits raggruppa limiti di parsing, abbassamento e runtime.
Il confronto copre output, diagnostica completa, byte consumati ed errori/quote nel nucleo supportato.
Le diagnostiche di abbassamento E0701/E0702 restano proprie della pipeline IR.
L'equivalenza generale non è dimostrata da una suite finita, specialmente con primitivi condivisi.

## Costo e reversibilità
Un secondo ciclo esecutivo e test differenziali, senza generazione nativa o bytecode.
Le tabelle dei binding a ID hanno costo logaritmico, memoria proporzionale ai binding vivi.
Riutilizzare il motore AST come adattatore non verificherebbe la nuova rappresentazione.
Run-ir è un comando sperimentale; run rimane il riferimento fino a una decisione successiva.
La rimozione del secondo motore non richiederebbe cambiamenti ai programmi HPL.
Non si assume che la IR sia più veloce: servono misure end-to-end con entrambe le pipeline.

## Fonti primarie
- [Rust Miri](https://github.com/rust-lang/miri/blob/master/README.md).
- [CPython: interpreter internals](https://github.com/python/cpython/blob/main/InternalDocs/interpreter.md).
- [Lua 5.4: motore di esecuzione](https://www.lua.org/source/5.4/lvm.c.html).

## Confini
Nessuna scelta di LLVM/Cranelift/C, ABI, CFG/SSA, ottimizzazione o auto-compilazione.
Input resta bloccante e gli errori runtime restano non recuperabili.
