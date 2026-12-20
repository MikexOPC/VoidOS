# Esecuzione dell'IR

## Scopo
Eseguire la prima IR strutturata e confrontarla con l'interprete AST.
Decisione 031; nessuna modifica a sintassi o semantica approvate.

## Contratto
Execute_ir_source(source, IrExecutionLimits) usa input vuoto e raccoglie l'output.
Execute_ir_source_with_io(source, IrExecutionLimits, RuntimeChannel) usa il canale iniettato.
IrExecutionLimits contiene parsing: ParseLimits, lowering: LoweringLimits, runtime: RuntimeLimits.
Il risultato è lo stesso ExecutionReport: output già prodotto e diagnostiche.
La pipeline esegue lower_source e controlli di supporto prima di qualsiasi effetto.
Il motore consuma soltanto IntermediateProgram: nessuna lettura dell'AST o dei nomi operativi.
La API pubblica non esegue IR costruite o alterate dal chiamante.
Frame, azioni e valori usano stack espliciti; le chiamate HPL non ricorrono nell'host.
Binding a ID in mappe ordinate per frame; globali distinti, mai locali del chiamante.
Scope e frame rilasciano i valori; stringhe condivise e quote usano gli stessi primitivi dell'AST.
Break/continue verificano il ciclo bersaglio e ripristinano scope/azioni come il riferimento.
Getline con destinazione risolve il binding una volta e aggiorna solo dopo lettura/controlli riusciti.
Print usa il piano del formato decodificato, senza reinterpretare backslash o escape già risolti.
L'ordine delle azioni del nucleo replica quello dell'AST per confrontare anche i limiti.
Il superamento dei limiti mantiene i codici runtime esistenti e gli span del sorgente.
Le quote sono logiche, non limiti RSS o scadenze temporali dell'input.

## CLI
Hplc run-ir file.hpl esegue la pipeline IR; hplc run mantiene l'interprete AST.
Exit code e canali stdout/stderr seguono run; i prompt vengono scritti prima della lettura.
Hplc ir rimane un comando di sola ispezione, senza esecuzione.

## Confini
Non genera codice nativo, non legge bytecode e non modifica l'IR durante l'esecuzione.
I costi del nuovo lowering possono far fallire la pipeline prima del runtime: E0701/E0702.
L'equivalenza differenziale riguarda il nucleo supportato che supera entrambe le pipeline.
Nessuna prova formale di equivalenza, nuova gestione della memoria o gestione recuperabile degli errori.
Prove e misure: [rapporto di verifica](verification_report.md).

## Buffer (decisione 042, fase 5)
Load di un buffer posseduto sposta il valore e lascia un segnaposto void; i prestiti clonano l'handle condiviso.
Le operazioni buffer_* sono in runtime/buffer, con quota maximum_buffer_bytes (1 MiB) ed errori E1006 e E1007.
La preflight non rifiuta più i buffer; l'interprete dell'AST (run) li rifiuta ancora con E0402.

## Struct (decisione 044, fase 5)
Task Construct e StoreField, valutazione di LoadField e dei prestiti di campo; stesso valore Struct del grafo (vedi flow_execution).
use_binding copia in profondità le struct copiabili e sposta le non copiabili. run (AST) rifiuta ancora le struct con E0402.
