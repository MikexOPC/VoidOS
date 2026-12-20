# 019: controllo della forma dei return

## Contesto e confronto
Applicare le decisioni 007 e 013 alle funzioni ordinarie, senza definire nuovi tipi.
Rust usa un risultato unitario quando il tipo è omesso; return senza operando restituisce ().
Go vieta risultati nel return di funzioni senza risultato; permette return nudi con risultati nominati.
Lua non dichiara il risultato: return può fornire zero o più valori, anche implicitamente alla fine.
Rust e Go collegano il ritorno alla firma; Lua privilegia flessibilità e risultati multipli.
Le differenze richiedono distinguere unità, assenza di risultato e risultati nominati.
Motivi storici, problemi empirici e rimpianti non verificati; non ne attribuiamo.

## Decisione
HPL mantiene void obbligatorio e un singolo risultato dichiarato, come già approvato.
E0209: return con espressione dentro una funzione ordinaria void.
E0210: return senza espressione dentro una funzione ordinaria con risultato.
Controllare ogni return, anche in blocchi e cicli, usando la firma della funzione corrente.
Riutilizzare la visita iterativa del contesto dei cicli, rinominandone il modulo privato.
Non introdurre una seconda visita delle istruzioni né cambiare AST o API pubbliche.

## Costi e conseguenze
Problema risolto: return esplicito incoerente con la presenza del risultato nella firma.
Beneficiari: autori di procedure e funzioni; futuro controllo completo dei tipi.
Costo aggiuntivo costante per istruzione; visita O(n), memoria O(n) limitata dai nodi AST.
Nessuna dipendenza o unsafe; reversibilità dell'implementazione senza modifica della sintassi.
La semantica approvata non cambia e non vengono eseguiti programmi.
Benchmark semantico: variazioni oltre 10% registrate anche nel parser invariato.
Si accetta il costo dei nuovi controlli nella visita esistente; regressioni non escluse.
Misure e ripetizione in compiler/semantic_analysis/return_verification.md.

## Confini
Non verifica tipo del risultato, percorsi senza return o raggiungibilità.
Main resta escluso dai nuovi errori: fine implicita 0 già approvata, return nudo non specificato.
Le regole dei cicli e i loro codici restano invariati.

## Fonti verificate il 2026-10-15
- [Rust: return](https://doc.rust-lang.org/reference/expressions/return-expr.html).
- [Go: return](https://go.dev/ref/spec#Return_statements).
- [Lua: return](https://www.lua.org/manual/5.4/manual.html#3.3.4).
