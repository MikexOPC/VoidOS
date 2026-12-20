# Prima rappresentazione intermedia

## Scopo
Convertire il nucleo verificato in una rappresentazione tipizzata indipendente dall'AST.
Decisione: ../decisions/intermediate_representation/030_ir_tipizzata_strutturata.md.
La CFG ha un [piano separato](control_flow/overview.md); è implementata fino alla tappa 4 (conversione, verifica con analisi dei binding, esecutore per confronti).

## Contratto
Lower_source riceve sorgente, ParseLimits e LoweringLimits, ed esegue l'analisi semantica.
LoweringReport contiene program: Option<IntermediateProgram> e diagnostiche.
Un errore impedisce la restituzione del programma intermedio, senza dump parziale sulla CLI.
Il modulo dipende da analisi, AST, diagnostica e decodifica della libreria standard, mai dal runtime.
Il risultato possiede i propri valori, senza riferimenti a sorgente, AST o strutture del parser.
Arene di espressioni e istruzioni usano indici; distruzione e stampa non ricorrono nell'albero.
I binding hanno ID univoci, nome diagnostico, tipo, mutabilità e funzione proprietaria.
Le funzioni hanno ID in ordine sorgente, parametri risolti, corpo e indicatore di main.
Variabili globali mantengono ordine di inizializzazione e proprietario assente.
Riferimenti e assegnazioni usano ID, preservando shadowing e visibilità dopo la dichiarazione.
Le strutture di controllo conservano la forma; break/continue portano l'ID del ciclo bersaglio.
Ogni espressione conserva tipo e span; ogni istruzione conserva lo span.
Nei progetti lo span identifica anche il sorgente tramite intervalli di byte disgiunti.
Operazioni aritmetiche sono controllate nel tipo, confronti tipizzati e logica a cortocircuito.
Costanti firmate includono -32768 e -9223372036854775808 senza costanti positive fuori tipo.
Stringhe UTF-8 decodificate; nomi delle chiamate risolti a funzioni o enum di API predefinite.
L'argomento destinazione di getline resta distinto dai valori e non può sfuggire alla chiamata.
Ordine di valutazione e comportamento restano quelli della specifica; nessuna esecuzione qui.

## Limiti e costo
LoweringLimits.maximum_nodes, default 100000: somma di istruzioni, espressioni, binding e funzioni.
Il tetto è controllato prima di inserire ogni elemento; overflow dei contatori controllato.
Il sorgente e le strutture di analisi restano limitati da ParseLimits.
Visita con stack espliciti; niente ricorsione per espressioni o istruzioni.
Ricerca con tabelle ordinate, costo O(n log n) entro il limite di profondità dei blocchi del parser.
Memoria O(n + byte del sorgente); quote logiche, non una misura della memoria RSS.
Un costrutto ancora non supportato genera E0701; superare il limite genera E0702.
Gli errori statici esistenti vengono conservati senza eseguire il programma.

## CLI
Hplc ir file.hpl produce un dump testuale sperimentale su stdout.
L'output è deterministico per lo stesso sorgente/versione; non è un formato di scambio stabile.
Errori di lettura/analisi/abbassamento: stdout vuoto, diagnostica su stderr, uscita diversa da zero.
Un guasto durante la scrittura può lasciare un dump parziale e viene propagato dalla CLI.
Non legge stdin e non scrive i print del programma.

## Confini
Non è SSA, non contiene ancora basic block, registri, puntatori raw o layout della memoria.
Non sceglie backend, ABI, target, gestione nativa delle stringhe o meccanismo dei trap.
Librerie senza main sono rappresentabili; presenza di main e successo runtime restano controlli distinti.
Run continua sull'AST; run-ir esegue l'IR, con [confronti differenziali](../runtime/ir_execution/overview.md).
La suite verifica casi del nucleo, senza costituire una prova formale di equivalenza generale.
Float/double/char, chiamate esplicite a main e conversioni non supportate vengono rifiutati.
Tipo Buffer, modalità di accesso dei binding (Owned, Shared, Exclusive), SharedBorrow/ExclusiveBorrow e le cinque operazioni buffer_* sono nell'IR (decisione 042, fase 4); run-ir le esegue dalla fase 5.
Struct (decisione 044, fase 4): IntermediateProgram.structs elenca nome, campi tipizzati e copiabilità; PrimitiveType::Struct(indice) è un tipo (il nome PrimitiveType resta per compatibilità).
Le espressioni Construct, LoadField, SharedFieldBorrow e ExclusiveFieldBorrow usano un percorso di indici di campo; l'istruzione StoreField scrive un campo. Lo spazio dei nomi delle struct è condiviso con le funzioni.
