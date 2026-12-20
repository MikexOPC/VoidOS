# 008: tipi fissi, riassegnazione e conversioni

Stato: approvata dall'utente.
Data: 2026-10-14.

## Contesto
L'utente approva tipi fissi, let per riassegnare e const per impedire modifiche.
Approva conversioni esplicite con troncamento verso zero e controllo di intervallo.
Questa scelta sostituisce la precedente idea in discussione di cambiare tipo con let.

## Confronto
Rust usa conversioni numeriche esplicite; float verso intero satura ai limiti e NaN diventa 0.
Go usa conversioni tipo(valore); float verso intero scarta la frazione.
Go lascia dipendente dall'implementazione il risultato non rappresentabile non costante.
Zig usa operazioni dedicate; intFromFloat tronca e segnala illegal behavior fuori intervallo.
Queste soluzioni distinguono conversione del valore e tipo della variabile.
Per noi saturazione nasconderebbe un errore e risultati dipendenti dal target sono indesiderati.
Il controllo esplicito richiede un percorso di errore in interprete e backend.
Motivi storici e rimpianti degli autori non verificati; non ne attribuiamo.
I compromessi sopra sono valutazioni del progetto.

## Decisione
Il tipo resta fisso; let riassegna un valore, anche nella stessa funzione.
Const impedisce modifiche; la violazione è errore di compilazione.
Un valore iniziale sostituito senza lettura produce un warning non bloccante.
Le conversioni usano tipo(valore) e non trasformano la variabile sorgente.
Verso intero troncare verso zero; segnalare risultati fuori intervallo, infinito e NaN.
Mantenere esplicite anche le conversioni potenzialmente imprecise verso float.

## Conseguenze
Problema risolto: modificare valori e rappresentazioni senza tipi variabili a runtime.
Beneficiari: autori dei programmi e implementatori del controllo dei tipi.
Costo: analisi dei valori non letti, controlli di conversione e relativi errori.
Reversibilità: cambiare let o la conversione modifica il significato dei programmi.
Visibilità tra moduli e propagazione degli errori richiedono regole separate.

## Fonti
- [Rust: conversioni numeriche](https://doc.rust-lang.org/reference/expressions/operator-expr.html#numeric-cast).
- [Go: conversioni](https://go.dev/ref/spec#Conversions).
- [Zig: intFromFloat](https://ziglang.org/documentation/master/#intFromFloat).

## Confini
Nessun codice aggiunto; verifica del comportamento e prestazioni non eseguibile ora.
