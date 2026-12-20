# 016: primi controlli semantici

## Scopo e decisione
Implementare unicità di int main e validità del contesto di break/continue.
Regole già concordate dall'utente; non modificare sintassi o politica dei tipi.
Marcare l'ingresso nell'AST per distinguerlo da funzioni ordinarie chiamate main.
Visitare le istruzioni iterativamente, con contesto separato per ogni funzione.
Limitare gli errori e ordinarli per posizione.

## Confronto
Rust ammette uscite da cicli con etichette e verifica il contesto.
Go ammette break anche per switch/select e supporta etichette.
C++ ammette break per cicli e switch, senza etichetta sull'istruzione.
HPL nella prima versione ammette uscite solo dai cicli, senza etichette.
Per noi aggiungere altre destinazioni aumenterebbe le regole del contesto.
Motivi storici e rimpianti non verificati; non ne attribuiamo.

## Conseguenze e confini
Beneficiari: autori dei programmi e futuro esecutore.
Costo O(n) in nodi; memoria del lavoro limitata dalla dimensione dell'AST.
La marcatura dell'ingresso è un cambiamento esplicito dell'API AST interna.
Non aggiunge dipendenze; non implementa un controllo completo dei tipi.
Un check senza errori non certifica ancora l'intero linguaggio.

## Fonti
- [Rust: cicli](https://doc.rust-lang.org/reference/expressions/loop-expr.html).
- [Go: break](https://go.dev/ref/spec#Break_statements).
- [C++: break](https://eel.is/c++draft/stmt.break).
