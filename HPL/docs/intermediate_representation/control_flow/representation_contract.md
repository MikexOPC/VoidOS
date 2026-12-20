# Contratto previsto per la CFG

## Scopo e stato
Descrivere la rappresentazione; la tappa 1 la realizza per il sottoinsieme in overview.md.
Input: IR strutturata verificata con ID di binding/funzione e span originali.
Output: funzioni con ingresso, blocchi e temporanei; nessun grafo parziale dopo errore.

## Modello
- Un solo ingresso per funzione, sempre il blocco 0; il programma conserva inizializzazione globale e funzioni distinte.
- Ogni blocco ha istruzioni lineari e un solo terminatore finale, obbligatorio per costruzione.
- Terminatori: salto, diramazione bool, ritorno e Unreachable (errore terminale definito: se eseguito, l'esecuzione fallisce).
- Un temporaneo può avere più definizioni (slot): il passo Copy porta il risultato di un ramo nello slot condiviso.
- Break e continue chiudono gli scope fino a quelli del ciclo bersaglio; il for chiude il proprio scope solo in uscita.
- Scope espliciti con EnterScope e LeaveScope; il ritorno chiude gli scope aperti dopo aver calcolato il valore.
- Letture, scritture, costanti, operatori, argomenti e chiamate diventano passi espliciti.
- Gli ID delle funzioni/binding mantengono la risoluzione gia verificata, compresi i moduli.
- I temporanei sono tipati; i risultati dei rami possono passare da slot espliciti, senza SSA.
- Ogni operazione mantiene lo span per attribuire un errore al file e alla posizione originali.
- Gli interi mantengono IntegerKind; nessun layout nativo si deduce dal contenitore Rust i128.
- I confini degli scope conservano esattamente durata logica dei binding e quote attuali.
- Le copie string conservano condivisione immutabile e conteggio del testo vivo esistenti.

## Preservazione del comportamento
Valutazione sinistra-destra: ogni argomento viene calcolato una sola volta nell'ordine scritto.
Per && e ||, il secondo operando sta solo sul ramo che deve realmente valutarlo.
If va al ramo scelto e poi al seguito, salvo return/break/continue o errore.
While torna alla condizione; for esegue inizializzazione una volta e aggiorna prima del test successivo.
Continue nel for va all'aggiornamento; break esce dal ciclo individuato, non da quello esterno.
Return calcola e conserva il risultato prima dei cleanup degli scope abbandonati.
L'uscita normale da void e main resta quella gia definita, incluso exit code 0-255.
Le uscite premature ripristinano gli scope necessari; nessun arco successivo dopo return.
Codice irraggiungibile resta sottoposto ai controlli statici precedenti, senza esecuzione nuova.
Chiamate e operazioni controllate possono terminare con errore e span; non producono poison.
L'inizializzazione dei moduli segue ancora l'ordine approvato, una volta per modulo.
Getline(&let nome) mantiene aggiornamento atomico, prompt e accesso limitato alla chiamata.
Non viene trasformato in un riferimento generale dal solo abbassamento del grafo.

## Verificatore e limiti
Verifica indici validi, tipi, successori e profondità di scope uguale in ogni punto di unione.
Prima di leggere un temporaneo, la sua definizione deve essere disponibile su ogni percorso entrante.
Un arco non attraversa una funzione: ogni grafo ha i propri blocchi e i salti li indicizzano.
Le chiamate usano Function ID con arità e tipi controllati. I blocchi irraggiungibili non sono analizzati.
Limiti configurabili per blocchi, temporanei, passi e celle di analisi; il numero di errori è uno.
Contatori e allocazioni si controllano prima della crescita; visite e distruzione senza ricorsione host.
Le analisi a punto fisso devono avere convergenza documentata e limite di lavoro esplicito.
Il futuro esecutore deve preservare anche i limiti osservabili, non solo l'output senza quote.

## Confini
Questo contratto non introduce API Rust pubbliche, comandi, codici diagnostici o default di quote.
Questi dettagli verranno fissati nei docs prima della tappa implementativa che li espone.
Non basta lasciare alberi di espressioni con effetti nascosti dentro le istruzioni del grafo.
Nessun nuovo costrutto di ownership diventa utilizzabile senza specifica e controllo associato.

## Passi aggiunti dalla tappa 3
- Call porta l'ID dell'espressione di origine (formati di print, diagnostica).
- ReadIntoBinding legge input in un solo binding mutabile e produce un temporaneo void.
- Discard sposta e rilascia un temporaneo: vita dei valori uguale alla pila dell'IR.
- Ogni temporaneo viene letto al massimo una volta (tranne gli slot dei rami, riscritti da Copy).

## Passi aggiunti dalla fase 4 dei tipi posseduti
- MoveBinding legge un binding buffer posseduto e lo rende indisponibile fino a un nuovo let.
- BorrowBinding legge un buffer senza spostarlo; l'esclusivo richiede un binding non const.
- Tutte le altre letture di binding restano LoadBinding (copia di scalari e string).
