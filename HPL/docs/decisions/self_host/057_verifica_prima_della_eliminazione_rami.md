# 057 - Verifica prima dell'eliminazione dei rami

## Scopo
Rendere i controlli self-hosted indipendenti dall'eliminazione dei rami if costanti.
Serve a chi usa check/build: CALL-004/005 valgono anche nel codice non raggiungibile.

## Confronto
- Rust distingue verifica dei tipi e valutazione delle costanti; i vincoli valutativi
  di una costante possono dipendere dalla sua effettiva valutazione.
- Go richiede condizioni booleane e assegna scope lessicali anche nei blocchi if.
  La specifica non introduce una sintassi di rami condizionali compilati separatamente.
- Zig permette di saltare l'analisi di rami con condizioni comptime note.
  Questo abilita codice dipendente dai tipi, con regole dedicate al contesto comptime.
Rimpianti storici non verificati; i modelli hanno scopi differenti.

## Decisione
Usare una fase di verifica che visita gli if costanti senza eliminarli.
L'emissione ottimizzata resta un secondo passaggio per build ed emit-llvm validi.
Check esegue soltanto la fase di verifica; il suo IR transitorio viene scartato.
I passaggi usano stati distinti per contatori, simboli e disponibilità dei valori.
Nei rami costanti ripristinare lo stato dei move dal solo percorso selezionato.
Le condizioni e i return nei rami scartati ricevono le stesse diagnostiche già definite.
I controlli restano statici: nessun programma dell'utente viene eseguito.

## Costi e limiti
Build valida attraversa due volte il sorgente; costo aggiuntivo giustificato dalla
correzione di errori precedentemente ignorati. Misurare il comportamento risultante.
La rappresentazione transitoria conserva l'architettura attuale e sarà sostituibile
con un'analisi semantica separata. Non aggiunge sintassi, API CLI o dipendenze.
La fusione della disponibilità nei rami dinamici richiede ancora lavoro dedicato.
La misura check da 100 chiamate è circa +13,9% sulla baseline a tre campioni;
gli altri casi misurati sono inferiori, quindi il confronto resta non conclusivo.
Si accetta il costo per applicare le regole statiche anche ai rami eliminati.

## Fonti
- https://doc.rust-lang.org/reference/const_eval.html
- https://go.dev/ref/spec#If_statements
- https://ziglang.org/documentation/master/#comptime
