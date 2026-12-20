# Piano di verifica e chiusura delle tappe CFG

## Scopo e stato
Fissare prove necessarie prima di sostituire una fase funzionante.
Tappe 1 e 2 realizzate; tappe 3-4 restano future e non sono dichiarate eseguite.

## Tappa 1: modello, convertitore e verificatore interni (realizzata)
Test in tests/intermediate_representation/control_flow_graph: conversione, rifiuti, limiti e verificatore.
Negativi coperti: indici invalidi, arco verso blocco inesistente, tipo incompatibile, uso prima della
definizione su un solo ramo, scope sbilanciati. Il terminatore assente non è rappresentabile per costruzione.
Il sottoinsieme rifiuta con E0901 ogni costrutto non convertito; la CLI non usa ancora il grafo.
Non coperto: confronto con l'esecuzione, fuzzing del grafo.

## Tappa 2: tutto il nucleo strutturato (realizzata, con riserve)
Coperti: if con/senza else, while, for, break/continue annidati, && e || con effetti, scope di for e return.
Test: control_structures, short_circuit, robustness (esempi del repository, catene di 200 operandi,
annidamento, limiti dei blocchi). Benchmark e misure in overview.md.
Riserve: nessun esecutore, quindi la preservazione dell'ordine di valutazione è verificata sulla forma del
grafo e non sul comportamento; getline con destinazione resta fuori; manca il fuzzing con mutazioni.

## Tappa 2: tutto il nucleo strutturato
If con/senza else, rami che ritornano, while e for, break/continue annidati.
&& e || con effetti negli operandi: verificare gli archi che saltano la valutazione.
Argomenti con effetti, ricorsione, globali e moduli: verificare sequenza e ID originali.
Scope: shadowing, uscita normale/return/break/continue e durata dei binding del for.
Input e stringhe: copie condivise, temporanei, prompt e sostituzione solo dopo input valido.
Per ogni costrutto: fixture HPL valida, grafo atteso e casi malformati per il verificatore.
Campioni generati e mutazioni verificano limiti e assenza di crash nei casi esercitati.
Benchmark da introdurre: tempo/memoria della conversione e dimensione del grafo per sorgenti crescenti.
Annotare espansione massima osservata e complessita; nessuna ottimizzazione senza misure.

## Tappa 3: eventuale esecutore del grafo
Confrontare AST, IR strutturata e CFG su output raccolto/scritto, exit code e input consumato.
Confrontare errori completi e span, inclusi overflow/divisione, I/O fallibile e inizializzazione.
Provare soglie di azioni/chiamate/binding/temporanei/testo/output e cleanup nei cicli.
Identificare come preservare il conteggio delle azioni prima di cambiare run-ir.
Esempi e suite attuali devono restare verdi; nuovi casi coprono ogni ramo introdotto.
Misurare prima/dopo con campioni ripetuti e stessi dati, conservando anche gli outlier.
Chiudere la tappa solo con docs, test, esempio, benchmark e limiti dichiarati.

## Tappa 4: preparazione dell'ownership
Analisi di disponibilita lungo rami/cicli, durata e possibili alias, inizialmente su grafi di test.
Definire un solo tipo posseduto e le sue regole con l'utente prima di esporlo nel linguaggio.
Il tipo e i controlli arrivano insieme; nessuna sintassi di prestito improvvisata dal convertitore.

## Confini
Non promette tempi di consegna, equivalenza formale o assenza universale di crash.
Il borrow checker non si considera implementato alla sola comparsa di blocchi e archi.

## Tappa 3: esecutore del grafo (realizzata, con riserve)
Confronto AST, IR e grafo su output raccolto e scritto, exit code, input consumato ed errori completi con span,
inclusi overflow, divisione, I/O fallibile e inizializzazione globale. Le suite esistenti AST/IR confrontano
ora anche il grafo; in più, esempi del repository con due input, programmi mirati e soglie di chiamate,
binding, output, riga di input e testo vivo (tests/runtime/ir_execution/flow).
Controllo di mutazione: disattivare Discard fa fallire il test sul testo vivo.
Riserve: la quota delle azioni non coincide con l'IR (decisione 040, pesi in runtime/flow_execution);
maximum_tasks e maximum_values non si applicano; run-ir non è stato modificato né sostituito.
Misure: benchmarks/results/2026_10_30_flow_execution_stage3.csv.

## Tappa 4: preparazione dell'ownership (analisi realizzate; tipo posseduto da decidere)
Realizzato: disponibilità dei binding lungo rami e cicli, letture uniche dei temporanei, ultimi usi (durata),
con test su grafi costruiti a mano e su programmi veri (tests/intermediate_representation/control_flow_graph/bindings).
Tutti i programmi convertiti nei test e negli esempi passano le nuove verifiche, senza falsi positivi osservati.
Non realizzato per scelta: nessun tipo posseduto, sintassi di prestito o regola di spostamento sui binding.
Decisioni da prendere con l'utente prima del codice: quale primo tipo posseduto, con quali operazioni di
spostamento e copia, come si dichiara un prestito (se esiste), cosa accade al rilascio e se il linguaggio
accetta un borrow checker o un modello più semplice. Il tipo e i suoi controlli arrivano insieme.
Limiti: E0908 solo se la dichiarazione è doppia su ogni percorso; nessuna analisi degli alias oltre il caso vuoto.
