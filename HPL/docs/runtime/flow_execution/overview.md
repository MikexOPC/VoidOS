# Esecutore del grafo del flusso

## Scopo
Eseguire il grafo a blocchi (tappa 3 della decisione [040](../../decisions/intermediate_representation/040_esecutore_del_grafo.md))
per confrontarlo con AST e IR. Non sostituisce run né run-ir e non ha un comando della CLI.

## Funzionamento
Execute_flow_source_with_io: lower_source -> build_control_flow -> preflight -> esecuzione; il canale è lo stesso.
FlowExecutionLimits raggruppa limiti di parser, abbassamento, grafo e runtime.
Stato: stack di frame esplicito, nessuna ricorsione dell'host; frame iniziale per l'inizializzazione globale.
Ogni frame ha temporanei, binding e scope. Un temporaneo letto viene spostato, quindi libera subito il testo.
Chiamata: gli argomenti passano al nuovo frame; il risultato torna nel temporaneo del chiamante.
Errori statici, formati di print, input, exit code 0-255 e span degli errori coincidono con run-ir.

## Buffer (decisione 042, fase 5)
MoveBinding sposta il valore lasciando un segnaposto void; BorrowBinding ne clona il riferimento. Le operazioni buffer_*
usano le stesse funzioni di run-ir (runtime/buffer), con quota maximum_buffer_bytes e errori E1006 e E1007.
Test differenziali IR e grafo: tests/runtime/ir_execution/flow/buffers.rs; benchmark buffer_throughput.

## Quote
Preservate come in run-ir: chiamate, binding vivi, output, riga di input, testo vivo.
Non applicabili: maximum_tasks e maximum_values (strutture interne dell'IR).
Diversa: maximum_steps. Ogni passo e terminatore costa 1; nei test il grafo termina con soglie minori o uguali.
Lo span di StepLimit è quello del passo che supera la soglia, non quello del task dell'IR.

## Come preservare il conteggio dell'IR (da fare prima di cambiare run-ir)
Pesi che sommano i task dell'IR: costante e lettura 1; negazione, binaria, chiamata e lettura in binding 2;
dichiarazione, assegnazione e scarto 2; incremento 1; ingresso di un blocco 1; uscita normale di un blocco 1.
Servirebbe distinguere l'uscita normale da quella anticipata (return, break, continue: peso 0) e pesare
cicli e salti (LoopCheck, LoopDecision, LoopStep). Non implementato: richiede una decisione sul modello.

## Confini
Nessun comando hplc, formato di scambio o garanzia di velocità. Le prestazioni sono misurate in
benchmarks/results/2026_10_30_flow_execution_stage3.csv (3 serie, 10 ripetizioni, include analisi e IR):
cicli e input vicini a run-ir, logica con && e if fino a circa 25% più veloce, ricorsione circa 28% più lenta
(alloca i temporanei a ogni chiamata). Campioni rumorosi; nessuna ottimizzazione applicata.

## Struct (decisione 044, fase 5)
Valore Struct = campi in Rc<RefCell<Vec<Value>>> (runtime/structure), condiviso da run-ir e dal grafo.
Costruzione, LoadField (copia profonda dei campi copiabili), BorrowField e StoreField navigano un percorso di indici.
Una struct copiabile si copia a ogni lettura per valore; una non copiabile si sposta (segnaposto void). I prestiti condividono l'handle.
I buffer nei campi si rilasciano con la struct (quota maximum_buffer_bytes). Nessuna quota nuova: la memoria è limitata da binding e annidamento (E1107).
Ogni passo costa 1 azione come gli altri. Benchmark: benchmarks/results/2026_10_31_flow_engine_structs.csv (una serie, rumore alto, nessuna regressione evidente sui casi senza struct).
