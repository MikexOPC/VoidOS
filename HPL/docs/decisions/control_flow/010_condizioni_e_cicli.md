# 010: condizioni e cicli

Stato: approvata dall'utente.
Data: 2026-10-14.

## Contesto
L'utente sceglie if, while e for in stile C/C++.
Approva condizioni bool, graffe obbligatorie, break, continue e scope del for.
Approva di evitare uscite etichettate verso cicli esterni nella prima versione.

## Confronto
C++ offre for a tre parti; continue raggiunge l'aggiornamento del for.
Consente condizioni convertibili a bool e corpi costituiti da una singola istruzione.
Go richiede condizioni booleane e blocchi; for copre anche il caso del while.
Rust distingue while booleano da for su iteratori e consente uscite etichettate.
Le soluzioni differiscono per familiarità sintattica e numero di forme supportate.
Per noi conversioni implicite, corpi senza graffe ed etichette ampliano le regole iniziali.
I costi indicati sono valutazioni del progetto, non difetti misurati negli altri linguaggi.
Motivazioni storiche e rimpianti ufficiali non verificati; non ne attribuiamo.

## Decisione
Conservare forma C/C++ di if, while e for con condizioni bool e corpi fra graffe.
Break abbandona il ciclo più interno; continue passa al suo controllo successivo.
Nel for continue esegue prima l'aggiornamento; break invece lo salta.
Fuori da un ciclo entrambi sono errori di compilazione.
La variabile nell'intestazione del for è limitata al ciclo.
Non introdurre etichette nella prima versione.

## Conseguenze
Problema risolto: controllo del flusso prevedibile con regole ridotte.
Beneficiari: autori dei programmi e implementatori del parser e dell'esecutore.
Costo: scope del ciclo, verifica del contesto e propagazione di break e continue.
Reversibilità: modificare ordine dell'aggiornamento o scope altera i programmi.
Le parti facoltative del for e i limiti di esecuzione richiedono accordi separati.

## Fonti
- [C++: for](https://eel.is/c++draft/stmt.for).
- [C++: continue](https://eel.is/c++draft/stmt.cont).
- [Go: for](https://go.dev/ref/spec#For_statements).
- [Rust: cicli](https://doc.rust-lang.org/reference/expressions/loop-expr.html).

## Confini
Nessuna implementazione o dipendenza aggiunta; test e benchmark non eseguibili ora.
