# Parser e AST

## Scopo
Riconoscere il primo sottoinsieme della sintassi approvata e produrre un AST.

## Funzionamento
Parse_source esegue il lexer; se il lessico è invalido non produce errori sintattici a cascata.
Discesa ricorsiva per dichiarazioni e istruzioni, precedence climbing per espressioni.
AST in arene: nodi conservati in liste, figli riferiti tramite indici.
Gli indici evitano distruzione o stampa ricorsiva di lunghe catene di operatori.
Gli argomenti includono MutableAccess(nome) per &let nome e SharedAccess(nome) per &nome, distinti dai valori.
I parametri hanno un accesso: Value, Shared (&tipo nome) o Exclusive (&let tipo nome); buffer è un tipo di dichiarazione.
Le struct (decisione 044, fase 2) hanno StructDeclaration con campi, FieldAccess per a.b.c, AssignField per let a.b = x
e SharedFieldAccess/MutableFieldAccess per &a.b e &let a.b. Un tipo identificatore è riconosciuto quando segue un
identificatore (Punto p). La semantica delle struct è in semantic_analysis/overview.md.
Il parser riconosce &nome e &let nome come argomenti e marcatori dei parametri; l'analisi ne controlla l'uso (docs/diagnostics/reference_errors.md).
Ogni nodo conserva il proprio intervallo nel sorgente.
Importazioni #use e public sono conservati nell'AST; il parser non legge dipendenze.
Recupero agli errori su terminatori, graffe e inizi di istruzione/dichiarazione.
Un AST parziale con diagnostica non è un programma valido.
Limiti configurabili: errori e nodi; profondità default 32 e tetto massimo 64.

## Uso
Cargo run --offline -- parse examples/parser/control_flow.hpl mostra l'AST.
Cargo test --offline verifica parser, lexer e CLI.

## Confini
Non verifica tipi, scope, duplicazione di main, const o correttezza dei percorsi return.
Non esegue programmi e non decodifica stringhe.
Classi e decimali restano da implementare; moduli: ../modules/overview.md.
Il for iniziale richiede tutte e tre le parti; parti facoltative restano da concordare.
