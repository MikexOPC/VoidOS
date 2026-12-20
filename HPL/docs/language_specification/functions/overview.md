# Risultati delle funzioni

## Scopo
Descrivere le forme concordate per il risultato delle funzioni ordinarie.

## Funzionamento
I parametri seguono le regole di entry_point_and_functions.md nella cartella superiore.
Il risultato con valore si dichiara dopo le parentesi dei parametri.
La forma senza risultato usa un indicatore prima del nome.
Il parser riconosce le firme; l'analisi semantica verifica forma e percorsi dei return ordinari.
Nomi e numero di argomenti delle chiamate ordinarie sono verificati nel singolo file.

## Confini
Non definisce conversioni, visibilità, metodi o comportamento delle chiamate.
Void è confermato; argomenti e risultati bool e interi verificati, altri tipi ancora parziali.

## Specifica
- [Dichiarazione del risultato](return_declarations.md).
- [Controlli sulla forma del return](return_checks.md).
- [Percorsi di ritorno](return_paths.md).
- [Chiamate ordinarie](function_calls.md).
- [Prima esecuzione e print](first_execution.md).
