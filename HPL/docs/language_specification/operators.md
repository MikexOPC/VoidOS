# Operatori

## Scopo e stato
Registrare gli operatori scelti dall'utente e la semantica approvata per OR logico.
Parser e controllo statico bool e interi implementati; esecuzione degli operatori ancora assente.

## Inventario approvato
- Aritmetici: +, -, *, /.
- Confronti: ==, !=, <, >, >=, <=.
- Logici: && e ||.
- Aggiornamento: ++ postfisso come istruzione, senza risultato di espressione.

## OR logico
- OPERATOR-001: || accetta due operandi bool e produce bool.
- OPERATOR-002: il risultato è vero quando almeno un operando è vero.
- OPERATOR-003: viene valutato prima l'operando sinistro.
- OPERATOR-004: se il sinistro è vero, il destro non viene valutato.
- OPERATOR-005: && ha precedenza maggiore di ||.
- OPERATOR-006: le parentesi permettono di cambiare il raggruppamento.

## Casi di conformità da implementare
- Falso OR falso produce falso.
- Falso OR vero produce vero.
- Vero OR falso produce vero.
- Vero OR vero produce vero.
- Sinistro vero: una chiamata nel destro non produce effetti.
- Sinistro falso: il destro viene valutato una volta.
- Vero OR falso AND falso produce vero con la precedenza concordata.
- Operando int in un operatore logico: errore E0208.
Sono requisiti dei test, non esempi eseguibili già verificati.

## Confini
! non è approvato; non aggiungere negazione logica implicitamente.
Precedenze nella grammatica lexical/grammar.ebnf; compatibilità bool e interi in variables/primitive_types.md.
Catalogo completo dei tipi, conversioni ed esecuzione del cortocircuito restano da completare.
Divisione intera troncata verso zero; divisione per zero produce errore.
L'overflow intero produce errore: vedere [regole](operators/integer_overflow.md).
Le conversioni da numeri a bool non sono introdotte da questa specifica.
La grammatica EBNF unica descrive il sottoinsieme del parser già implementato.

## Motivazione
- [Decisione 003](../decisions/003_or_logico.md).
- [Incremento: regole approvate](operators/increment_statement.md).
