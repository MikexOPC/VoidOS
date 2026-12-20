# Sintassi del sottoinsieme iniziale

## Scopo
Formalizzare i costrutti già concordati prima del parser.

## Funzionamento
Grammatica unica in ../lexical/grammar.ebnf, con produzioni lessicali e sintattiche.
Programma: dichiarazioni di variabili globali, main e funzioni ordinarie.
Dichiarazioni int e bool; tipi ulteriori della bozza riconosciuti come nomi di tipo.
Variabili inizializzate; const precede il tipo; suffisso opzionale solo dopo nomi int.
Main ha forma int main(); function richiede void prefisso oppure : tipo come risultato.
Blocchi fra graffe contengono dichiarazioni, let, incremento, chiamate e controllo del flusso.
For iniziale: dichiarazione o let, condizione, let o incremento; tutte le parti presenti.
Espressioni: nomi, interi, booleani, stringhe grezze, chiamate, parentesi e meno unario.
Precedenze dalla minore: ||, &&, == !=, < > <= >=, + -, * /, meno unario, chiamate.
Operatori binari associativi sintatticamente a sinistra; tipi e validità verificati dopo.
La distinzione fra chiamata e conversione tipo(valore) è effettuata nell'analisi semantica.

## Confini
La sintassi non certifica tipi bool delle condizioni, const o numero di main.
Suffissi sono conservati come nomi, non interpretati come catalogo completo di tipi.
Non introduce ++ prefisso, !, --, assegnazione senza let o dichiarazioni non inizializzate.
Le forme ancora non specificate non sono aggiunte per analogia con C/C++.

## Verifica
Gli esempi in examples/parser sono analizzati nei test end-to-end, non eseguiti.
I casi invalidi in tests/parser/fixtures hanno errori attesi.
