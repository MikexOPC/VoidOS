# Glossario

## Scopo
Definire i termini usati nei documenti e, successivamente, nel codice.

## Termini
- Sorgente: testo del programma da analizzare.
- Token: elemento lessicale con categoria e posizione nel sorgente.
- Lexer: fase che trasforma il sorgente in token.
- Parser: fase che riconosce la struttura dei token secondo la grammatica.
- Grammatica: regole che descrivono le forme valide del codice.
- EBNF: notazione per scrivere la grammatica di riferimento.
- Sintassi: forma scritta dei costrutti del linguaggio.
- Semantica: significato e comportamento dei costrutti.
- Nodo: elemento di una rappresentazione ad albero.
- AST: albero sintattico astratto prodotto dal parser.
- Arena: lista che conserva nodi, collegati attraverso indici anziché contenitori ricorsivi.
- Precedenza: priorità degli operatori nel raggruppamento delle espressioni.
- Associatività: raggruppamento degli operatori con uguale precedenza.
- Recupero sintattico: ripresa dell'analisi dopo un errore a una posizione riconoscibile.
- Scope: ambito nel quale un nome può essere risolto.
- Shadowing: dichiarazione interna che nasconde temporaneamente un nome esterno.
- Symbol: associazione fra un nome dichiarato e il suo significato.
- Type: insieme di valori e operazioni consentite.
- Firma: nome, parametri e risultato dichiarati per una funzione.
- Arità: numero di argomenti o parametri di una chiamata o funzione.
- Overload: più funzioni con lo stesso nome e firme diverse.
- Categoria di espressione: tipo statico bool, interi e string/void, categoria differita o non verificabile.
- Contesto di tipo: tipo richiesto da destinazione, parametro, risultato o operando tipato.
- Postordine: visita che elabora i figli di un nodo prima del nodo stesso.
- Suffisso di tipo: annotazione dopo il nome che seleziona il tipo della dichiarazione.
- i16, i32, i64: interi con segno a 16, 32 e 64 bit; int senza suffisso equivale a i32.
- IntegerKind: i tipi con segno precedenti e u8/u32/u64, senza segno a 8/32/64 bit; definito in src/integer_kind.rs.
- Conversione numerica: produzione esplicita di un valore con altro tipo numerico.
- Troncamento verso zero: eliminazione della parte frazionaria, anche per valori negativi.
- NaN: valore in virgola mobile che rappresenta un risultato non numerico.
- Riassegnazione: sostituzione del valore di una variabile esistente, mantenendone il tipo.
- Iterazione: singola esecuzione del corpo di un ciclo.
- Controllo del flusso: regole che determinano quale istruzione viene eseguita successivamente.
- Completamento normale: passaggio alla successiva istruzione senza return, break o continue.
- Raggiungibilità: possibilità di arrivare a un'istruzione secondo le regole statiche del linguaggio.
- Cursor: stato di avanzamento nel sorgente, con posizione in byte, riga e colonna.
- CLI: interfaccia a riga di comando dell'eseguibile.
- Stringa grezza: testo delimitato conservato dal lexer senza decodificare gli escape.
- BOM: marcatura iniziale della codifica di un file.
- Analisi semantica: verifica di nomi, scope e tipi.
- Diagnostica: errore, avviso o informazione associata al sorgente.
- Interprete: esecutore di una rappresentazione del programma.
- IR: rappresentazione intermedia fra analisi e generazione; [termini](intermediate_representation/glossary.md).
- Instruction: singola operazione rappresentata nell'IR.
- Backend: componente che traduce una rappresentazione in codice di destinazione.
- Runtime: supporto necessario durante l'esecuzione del programma.
- Frame: stato di una chiamata, con scope e punti di ripristino degli stack.
- Azione di esecuzione: singolo passo interno dello scheduler dell'interprete.
- Piano di formato: sequenza verificata di testo e segnaposto di print.
- EOF: fine del flusso di input, distinta da una riga vuota.
- Testo vivo: byte UTF-8 delle allocazioni testuali ancora riferite dal programma.
- Testo decimale: segno ASCII facoltativo e cifre ASCII in base dieci, secondo le regole dell'API.
- Risorsa Windows: contenuto incorporato in un eseguibile, per esempio un'icona.
- Target: piattaforma per cui si genera il programma.
- LLVM: infrastruttura di ottimizzazione e generazione del codice.
- Inkwell: interfaccia Rust sopra le API LLVM tramite llvm-sys.
- Cranelift: generatore di codice scritto in Rust.
- Bytecode: istruzioni destinate a una macchina virtuale.
- Ownership: regole sulla proprietà e durata delle risorse.
- Borrowing: regole per accedere a risorse attraverso riferimenti in prestito.
- Accesso modificabile: permesso temporaneo di scrittura su una variabile, espresso con &let.
- Garbage collector: sistema che recupera automaticamente memoria non più raggiungibile.
- Unsafe: operazioni con obblighi di sicurezza a carico del programmatore.
- Overflow: risultato aritmetico fuori dall'intervallo rappresentabile.
- ABI: convenzioni di chiamata e rappresentazione usate per l'interoperabilità.
- Freestanding: ambiente che non presume servizi di un sistema operativo.
- Benchmark: misura ripetibile di prestazioni su un carico definito.
- Golden test: confronto con un risultato atteso salvato in un file.
- Fuzzing: verifica con input generati o mutati per trovare difetti.
- Test end-to-end: verifica dell'intero percorso di un programma.
- Test differenziale: confronto fra esecutori o configurazioni equivalenti.
- Buffer: sequenza di byte posseduta a lunghezza fissa (proposta, 042).
- Riferimento di chiamata: accesso &x condiviso o &let x esclusivo, valido per una sola chiamata (proposta, 042).
- Struct: tipo nominale con campi; il suo nome è anche il costruttore. Copiabile se tutti i campi lo sono, altrimenti si sposta (044).
- Array a lunghezza fissa: sequenza omogenea di lunghezza costante nel tipo, indicizzata da 0 a N-1 con controllo a runtime (045).
## Uso e confini
- Componente UI: albero dichiarativo nominato, istanziabile dentro una finestra o un altro componente.
- Canvas logico: superficie di rendering cui appartengono dimensioni e coordinate della UI.
I termini sono condivisi dalle specifiche, dalle decisioni e dalla roadmap.
Termini: [editor](editor/glossary.md), [moduli](language_specification/modules/glossary.md), [memoria](language_specification/memory/glossary.md).
