# Termini del grafo del flusso

## Scopo
Precisare il lessico del contratto CFG; integra ../glossary.md.

## Termini
- Block ID: indice di un basic block nella funzione proprietaria.
- Terminatore: unica operazione finale che indica successori, ritorno o errore terminale.
- Predecessore: blocco con un arco verso il blocco considerato.
- Successore: blocco raggiungibile con un singolo arco di controllo.
- Temporaneo: risultato esplicito di un singolo passo di valutazione.
- Posizione di memoria o place: destinazione identificata di lettura/scrittura, non un puntatore raw.
- Cleanup di scope: operazioni che concludono binding e temporanei lungo un'uscita.
- Analisi di flusso: propagazione di informazioni fra i blocchi lungo gli archi.
- Punto fisso: stato nel quale un'ulteriore propagazione non cambia le informazioni.
- Passo (step): operazione lineare di un blocco, con span, che legge o definisce temporanei e binding.
- Slot: elemento di frame che contiene un temporaneo; si svuota quando il valore viene letto.
- Unreachable: terminatore di errore definito, per blocchi che nessun percorso valido raggiunge.
- Spostato: binding buffer il cui valore è passato altrove su almeno un percorso; usarlo è E1001.
- Disponibilità: un binding è disponibile in un punto se è dichiarato e il suo scope è aperto su ogni percorso.
- Ultimo uso: passo dopo il quale un binding non viene più letto su nessun percorso.
- Slot condiviso: temporaneo con più definizioni, usato per portare il risultato di un ramo (&& e ||).
- Grafo del flusso: insieme di blocchi e temporanei di una funzione, con ingresso nel blocco 0.
- Verificatore: controllo di indici, tipi, terminatori e altri invarianti della rappresentazione.

## Confini
Questi termini non definiscono nuove espressioni HPL o garanzie gia disponibili.
