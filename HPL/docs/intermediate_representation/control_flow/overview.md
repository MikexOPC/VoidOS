# Rappresentazione a grafo del flusso

## Scopo e stato
Preparare analisi della memoria esplicite, conservando il nucleo HPL attuale.
Tappe 1-4 della decisione [038](../../decisions/intermediate_representation/038_piano_grafo_del_flusso.md) implementate:
modello a blocchi, convertitore e verificatore interni per tutto il nucleo strutturato.
Esecutore: [contratto](../../runtime/flow_execution/overview.md). Tipi posseduti e controllo dei prestiti non esistono ancora.

## Funzionamento
IR strutturata verificata -> linearizzazione -> grafo limitato -> verifica degli invarianti.
Modello e preservazione del comportamento: [contratto](representation_contract.md).
Ordine e criteri di chiusura: [piano di verifica](verification_plan.md).
Termini: [glossario](glossary.md); memoria: ../../language_specification/memory/overview.md.

## Interfaccia
Modulo intermediate_representation::control_flow, instabile e non promessa come API pubblica.
- convert_to_control_flow(programma, limiti): solo conversione; nessun grafo parziale dopo un errore.
- verify_control_flow(programma, grafo, limiti): controlla anche grafi costruiti a mano.
- build_control_flow(programma, limiti): conversione seguita dalla verifica.
Errori E0901-E0906: [catalogo](../../diagnostics/control_flow/overview.md).

## Sottoinsieme convertito
Dichiarazioni, assegnazioni, incremento, valutazioni, chiamate, blocchi annidati, return,
if/else, while, for, break, continue, && e ||, getline con destinazione (passo ReadIntoBinding).
L'espressione usata come istruzione termina con Discard: il valore viene scartato subito, come nell'IR.
Il codice dopo return, break o continue nello stesso blocco non viene convertito.
Un blocco di unione senza predecessori, o una funzione non void che esce dal fondo, termina con Unreachable.
Per && e || il secondo operando sta in un blocco proprio; il risultato passa da un temporaneo condiviso
(Copy nel ramo che valuta, LoadConstant in quello che salta), definito su entrambi i percorsi.

## Limiti e costo
ControlFlowLimits: maximum_blocks 100000, maximum_temporaries 1000000, maximum_steps 1000000,
maximum_analysis_cells 100000000 (blocchi per temporanei che attraversano blocchi, e tetto del lavoro).
I contatori si controllano prima di ogni crescita; conversione e visite usano stack espliciti, senza ricorsione.
Conversione: lineare nel numero di nodi IR. Verifica di tipi e scope: lineare.
Definizioni: analisi solo sui temporanei letti fuori dal blocco che li definisce, in ordine inverso
di post-ordine fino al punto fisso; costo blocchi x temporanei trasversali / 64 per passata.
Misure del 2026-10-30 (benchmarks/results/2026_10_30_control_flow_stage2.csv, 3 serie, 10 ripetizioni):
da 100 a 2000 cicli con && e if (da 901 a 18001 blocchi) la conversione cresce in modo lineare
(circa 0,5 ms e 9 ms per conversione); la verifica cresce 2-3 volte per raddoppio (1 ms e 27-38 ms),
cioè con un termine superlineare dovuto ai bit. Espansione osservata: circa 1 blocco ogni 2 nodi IR.

## Confini
Il comando ir e l'esecutore run-ir mantengono la rappresentazione attuale.
Nessuna nuova sintassi, SSA, dipendenza LLVM o formato stabile in questa fase.
La realizzazione del solo grafo non costituisce un controllo dei prestiti.
Benchmark: cargo bench --bench control_flow_throughput. Nessuna ottimizzazione applicata senza misure.

## Analisi dei binding (tappa 4)
Il verificatore controlla anche la disponibilità: un binding letto, scritto, incrementato o riempito da input
deve essere dichiarato e ancora nello scope su ogni percorso (E0907); una dichiarazione su un binding già
disponibile su ogni percorso è E0908. Parametri disponibili all'ingresso, globali sempre disponibili nelle funzioni.
Ogni temporaneo si legge una volta sola nei blocchi raggiungibili (E0909): è la regola di spostamento dei valori.
find_last_binding_uses(programma, grafo, funzione, limiti) calcola con una analisi all'indietro gli ultimi usi
dei binding locali (durata): base per rilasci e prestiti futuri, non ancora usata dal convertitore o dall'esecutore.
Alias: non esistono riferimenti nel nucleo; getline(&let x) scrive un solo binding e non lo fa sfuggire, quindi
l'insieme degli alias è vuoto per costruzione. Tipi posseduti e prestiti: nessuna sintassi o tipo è stato introdotto.
Costo: bitset per i soli binding usati, visita in ordine inverso di post-ordine; stesso tetto maximum_analysis_cells.
Misure 2026-10-30 (benchmarks/results/2026_10_30_control_flow_stage4.csv): la verifica costa circa +45-60% rispetto
alla tappa 2 (circa 1 microsecondo in più per blocco), con la stessa forma di crescita; la conversione è invariata.

## Spostamenti e prestiti (decisione 042, fase 4)
Il passo MoveBinding sposta un binding buffer posseduto; BorrowBinding (Shared o Exclusive) lo presta senza spostarlo.
Un parametro riferimento inoltrato ad altre chiamate diventa un prestito, mai uno spostamento.
L'analisi di disponibilità tiene due insiemi: disponibile su ogni percorso e spostato su qualche percorso. Un uso su un
binding non disponibile è E1001 se è stato spostato, E0907 altrimenti. Un let su un buffer spostato lo ricostruisce.
Il rilascio è implicito (fine scope, fine funzione, Discard). Il verificatore si ferma al primo errore di ogni funzione.
Hplc check abbassa il programma e costruisce il grafo dopo l'analisi: così segnala E1001 con la posizione sorgente.
Gli esecutori (run-ir, grafo) eseguono i buffer dalla fase 5; run (AST) li rifiuta con E0402.

## Struct (decisione 044, fase 4)
Quattro passi nuovi: Construct (costruttore posizionale), LoadField (lettura per valore di un campo copiabile), BorrowField (prestito Shared o Exclusive di un campo) e StoreField.
Un binding struct non copiabile si sposta (MoveBinding) come un buffer; uno copiabile si copia (LoadBinding). Le letture di campo non spostano mai: lo spostamento parziale è vietato.
Campi, prestiti di campo e scritture richiedono il binding disponibile: dopo lo spostamento dell'intera struct danno E1001; un let sulla struct la ricostruisce.
Il verificatore controlla percorso non vuoto e valido, tipo del campo, campi copiabili in LoadField, mutabilità e numero e tipo dei valori di Construct.
Gli esecutori run-ir e grafo eseguono le struct dalla fase 5.
