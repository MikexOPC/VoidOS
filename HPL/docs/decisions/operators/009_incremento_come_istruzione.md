# 009: incremento come istruzione

Stato: approvata dall'utente.
Data: 2026-10-14.

## Contesto
L'utente vuole cicli nello stile C/C++ e approva nome++ per incrementare di uno.
La proposta accettata limita l'incremento alle istruzioni, senza forma prefissa.

## Confronto
C++ permette incremento postfisso come espressione che produce il valore precedente.
Go usa ++ come istruzione, non come espressione, e non prevede la forma prefissa.
Rust non offre ++; la modifica numerica può usare assegnazione composta.
Per noi una forma che produce un risultato introduce distinzione fra valore ed effetto.
La forma di Go conserva l'aggiornamento compatto senza tale distinzione.
Omettere ++ come Rust sarebbe semplice, ma non soddisfa la preferenza dell'utente.
Motivazioni storiche e rimpianti ufficiali non verificati; non ne attribuiamo.
I compromessi descritti sono valutazioni progettuali.

## Decisione
Ammettere nome++; come istruzione che incrementa di uno mantenendo il tipo.
Ammettere nome++ nell'aggiornamento del for.
Non produrre un valore e non ammettere ++nome.
Applicare le regole const e mantenere separata la decisione sull'overflow.

## Conseguenze
Problema risolto: aggiornamento compatto, soprattutto nei cicli.
Beneficiari: autori dei programmi e lettori della sintassi.
Costo: riconoscimento lessicale, istruzione del parser e verifica della mutabilità.
Reversibilità: permetterlo come espressione cambierebbe grammatica e semantica.
L'equivalenza sul valore con let deve essere testata sui tipi ammessi.

## Fonti
- [C++: incremento postfisso](https://eel.is/c++draft/expr.post.incr).
- [Go: istruzioni incremento](https://go.dev/ref/spec#IncDec_statements).
- [Rust: assegnazioni composte](https://doc.rust-lang.org/reference/expressions/operator-expr.html#compound-assignment-expressions).

## Confini
Nessun codice o dipendenza aggiunta; test e benchmark non ancora eseguibili.
