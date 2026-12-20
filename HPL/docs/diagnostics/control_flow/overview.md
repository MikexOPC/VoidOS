# Errori della rappresentazione a blocchi

## Scopo
Definire i fallimenti di conversione e verifica del grafo del flusso (decisione 038, tappe 1-4).
Il grafo è interno: nessun comando della CLI lo produce ancora, quindi gli errori arrivano dall'API.

## Funzionamento
| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0901 | Il costrutto non è ancora convertito nella rappresentazione a blocchi. | Usa un programma intermedio con main di tipo intero. |
| E0902 | Limite della rappresentazione a blocchi superato. | Riduci il programma o aumenta i limiti della rappresentazione a blocchi. |
| E0903 | Il riferimento a blocco, temporaneo, binding o funzione non è valido. | Usa solo indici esistenti nella stessa funzione e nello stesso programma. |
| E0904 | I tipi dei temporanei o dei binding non sono compatibili con l'operazione. | Usa operandi del tipo richiesto dall'operazione. |
| E0905 | Un temporaneo viene letto prima di essere definito su ogni percorso. | Definisci il temporaneo in un passo che precede la lettura su ogni percorso. |
| E0906 | Gli scope aperti non sono coerenti con i percorsi del grafo. | Chiudi ogni scope aperto prima del ritorno e mantieni la stessa profondità nei punti di unione. |
| E0907 | Un binding viene usato quando non è disponibile su ogni percorso. | Dichiara il binding prima dell'uso e non usarlo dopo la fine del suo scope. |
| E0908 | Un binding viene dichiarato mentre è ancora disponibile. | Chiudi lo scope del binding prima di dichiararlo di nuovo. |
| E0909 | Un temporaneo viene letto più di una volta. | Ogni temporaneo si legge una sola volta: calcola di nuovo il valore o copialo. |
| E1001 | Il valore è stato spostato e non è più disponibile. | Usa buffer_copy(&nome) prima di spostarlo oppure assegna di nuovo la variabile con let. |

Esempi:
- E0901: un programma intermedio il cui main non ha risultato intero, ottenuto modificando la IR a mano.
- E0902: ControlFlowLimits con maximum_steps, maximum_temporaries, maximum_blocks o maximum_analysis_cells troppo bassi.
- E0903: un Jump verso un blocco inesistente, un temporaneo o un binding fuori intervallo.
- E0904: una costante booleana caricata in un temporaneo intero, o una chiamata con il numero di argomenti sbagliato.
- E0905: un blocco di unione che legge un temporaneo definito solo su uno dei due rami.
- E0906: LeaveScope senza EnterScope, return con scope aperto o unione con profondità diverse.
- E0907: un LoadBinding dopo la fine dello scope che dichiara il binding, o su un solo ramo.
- E0908: due DeclareBinding dello stesso binding in sequenza, senza fine di scope fra l'una e l'altra.
- E0909: due passi che leggono lo stesso temporaneo, anche su percorsi alternativi (scelta voluta).
E1001: buffer b = a; poi buffer_len(&a), anche su percorsi condizionali o in un ciclo.

## Confini
Il convertitore produce al massimo un errore e nessun grafo parziale.
Il verificatore si ferma al primo errore, nell'ordine: riferimenti e tipi, scope, definizioni.
Un blocco senza terminatore non è rappresentabile: ogni Block lo possiede per costruzione.
Non sono errori di esecuzione: nessun esecutore del grafo esiste ancora.
E0907 e E0908 si basano su una analisi "su ogni percorso": una dichiarazione doppia solo su alcuni percorsi,
ad esempio dentro un ciclo senza scope, non viene segnalata (limite noto, vedi known_issues).
