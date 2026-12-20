# 017: scope delle variabili

Stato: regole approvate esplicitamente dall'utente il 2026-10-14.

## Confronto
Rust rende i binding locali visibili dopo la dichiarazione e permette shadowing.
Go distingue blocchi e parametri, vietando duplicati secondo le sue regole di dichiarazione.
Lua usa scope lessicali e permette variabili locali che nascondono nomi esterni.
HPL vieta duplicati nello stesso scope e permette nomi uguali nei blocchi interni.
Le differenze riguardano ridichiarazioni e visibilità nell'inizializzatore.
Motivi storici e rimpianti non verificati; non ne attribuiamo.

## Decisione
Binding visibile dopo la dichiarazione fino alla fine del blocco.
Parametri e blocco principale della funzione condividono lo scope locale.
Le funzioni vedono le variabili globali del sorgente; gli inizializzatori globali seguono l'ordine.
La dichiarazione locale non è visibile nel proprio inizializzatore; può essere visibile un nome esterno.
For ha uno scope per intestazione, condizione, corpo e aggiornamento.
Applicare alle riassegnazioni e incrementi la regola const già approvata.
Risolvere i nomi di variabile; le chiamate visitano gli argomenti, non verificano ancora il callee.

## Conseguenze
Problema risolto: visibilità e mutabilità di binding senza introdurre tipi dinamici.
Beneficiari: autori dei programmi e futuro controllo dei tipi.
Costo O(n log n): tabella ordinata con pile di binding e rollback alla fine dello scope.
Visita iterativa, senza clonare tutti i globali per ogni funzione.
Reversibilità: cambiare scope o shadowing altera il significato dei programmi.

## Fonti e confini
- [Rust: scope](https://doc.rust-lang.org/reference/names/scopes.html).
- [Go: dichiarazioni](https://go.dev/ref/spec#Declarations_and_scope).
- [Lua: visibilità](https://www.lua.org/manual/5.4/manual.html#3.5).
Non verifica tipi, nomi di funzioni, import o memoria; nessuna nuova dipendenza.
