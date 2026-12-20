# Specifica del linguaggio

## Scopo
Definire sintassi e semantica prima della loro implementazione.

## Funzionamento
Prima discutere con l'utente le regole in design_discussion.md.
Dopo l'accordo, registrare ricerca e decisioni per ogni feature non banale.
Scrivere una grammatica EBNF in un solo file di riferimento.
Associare a ogni regola casi validi, casi non validi ed errori attesi.
Collegare poi ogni regola a test di conformità ed esempi verificati.

## Confini e stato
Esistono regole approvate per main, dichiarazione delle funzioni e forma dei parametri.
Regole minime approvate nella decisione 013; grammatica unica con lessico e sintassi iniziale.
Parser, AST, analisi ed esecuzione disponibili per il nucleo documentato; tipi ancora parziali.
Le proposte non sono esempi eseguibili né scelte definitive.
Nome: HPL (Hardware Programming Language); estensione: .hpl. Formato binario non fissato.

## Discussione
- [Componenti e finestre](user_interface/overview.md).
- [Regole da concordare](design_discussion.md).
- [Punto di ingresso e funzioni: regole approvate](entry_point_and_functions.md).
- [Operatori: inventario e OR logico](operators.md).
- [Dichiarazioni intere e parametri](integer_declarations.md).
- [Output formattato e nuova riga](formatted_output.md).
- [Risultati delle funzioni](functions/return_declarations.md).
- [Variabili, const e conversioni](variables/assignment_and_conversion.md).
- [Incremento come istruzione](operators/increment_statement.md).
- [Condizioni e cicli](control_flow/conditions_and_loops.md).
- [Lessico e grammatica iniziale](lexical/overview.md).
- [Sintassi del parser iniziale](syntax/overview.md).
- [Moduli locali con #use e public](modules/overview.md).
- [Base della memoria: stringhe condivise e ownership futura](memory/overview.md).
