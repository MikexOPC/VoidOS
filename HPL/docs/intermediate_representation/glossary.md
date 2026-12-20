# Termini della rappresentazione intermedia

## Scopo
Definire i termini della nuova fase; integra ../glossary.md.

## Termini
- Lowering o abbassamento: traduzione verso una rappresentazione più esplicita del programma.
- IR strutturata: rappresentazione che conserva blocchi, condizioni e cicli del linguaggio.
- Binding ID: indice univoco di una variabile, indipendente dal nome e dallo shadowing.
- Function ID: indice della funzione definita nel sorgente, usato dalle chiamate risolte.
- Scope del binding: regione lessicale in cui quel nome identifica la variabile.
- CFG: grafo del flusso di controllo, con archi fra blocchi di istruzioni.
- Basic block: sequenza di operazioni con un solo ingresso e una terminazione esplicita.
- SSA: forma in cui ogni valore assegnato ha una sola definizione.
- Trap: interruzione definita dell'esecuzione per una condizione non ammessa.
- Poison: valore speciale di LLVM che richiede cautele per preservare la semantica sorgente.
- Dump: stampa diagnostica della rappresentazione interna, senza formato stabile promesso.
- Frame: stato di una chiamata attiva, con binding locali, scope e punti di ripristino.
- Dispatch: scelta dell'operazione da eseguire in base alla variante dell'azione o istruzione.

## Confini
Questi termini non introducono sintassi HPL, un backend o garanzie di memoria nuove.
[Termini del piano CFG](control_flow/glossary.md).
