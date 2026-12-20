# 018: controllo statico delle condizioni booleane

## Problema e confronto
Applicare CONTROL-003 e OPERATOR-001 alle espressioni riconosciute dal parser.
Rust richiede bool nelle condizioni e negli operatori logici: evita conversioni implicite.
Go richiede espressioni booleane nelle condizioni; la stessa distinzione guida && e ||.
Lua accetta qualunque valore: false e nil sono falsi, anche zero è vero.
La flessibilità di Lua richiede conoscere queste regole per interpretare una condizione numerica.
HPL segue la regola bool già approvata, coerente con Rust e Go.
Motivazioni storiche e rimpianti dei progettisti non verificati; non ne attribuiamo.

## Decisione implementativa
Conservare nei binding la categoria del tipo dichiarato e visitare le espressioni dal basso.
Usare una visita iterativa e una tabella per indice AST, senza ricorsione aggiuntiva.
Distinguere bool, risultato non bool e risultato ancora non verificabile.
E0207: condizione nota non bool. E0208: operando logico noto non bool.
Un errore logico rende il risultato non verificabile, evitando errori a cascata.
Controllare entrambi gli operandi staticamente, anche quando esiste cortocircuito a runtime.
Le chiamate hanno categoria non verificabile finché non viene controllata la loro firma.
Non scegliere tipi dei letterali, promozioni intere o compatibilità dei confronti.

## Costi e confini
Beneficiari: chi scrive condizioni e combinazioni logiche nei programmi HPL.
Costo: O(n log n) per risoluzione dei nomi, O(n) spazio limitato dai nodi del parser.
Nessuna nuova dipendenza, sintassi o conversione implicita.
Il controllo parziale può essere sostituito dal controllo completo senza cambiare le regole approvate.
Non certifica assegnazioni, aritmetica, firme, return, intervalli o sicurezza del runtime.
Benchmark invariato: check cresce del 12,3%/10,1%/1,4% per 100/1000/10000 dichiarazioni.
Si accetta il costo dei nuovi controlli; parser invariato con variazioni fino al 29%.
Confronto e limiti delle misure nel rapporto compiler/semantic_analysis/boolean_verification.md.

## Fonti verificate
- [Rust: bool](https://doc.rust-lang.org/reference/types/boolean.html).
- [Rust: operatori](https://doc.rust-lang.org/reference/expressions/operator-expr.html).
- [Go: condizioni](https://go.dev/ref/spec#If_statements).
- [Lua: condizioni](https://www.lua.org/manual/5.4/manual.html#3.3.4).
