# Conversioni intere

## Scopo
Verificare le conversioni tra tipi interi e mantenere distinta la conversione dalla valutazione del suo argomento.

## Funzionamento
ExpressionType riconosce internamente nomi e risultati delle tre conversioni.
Function_calls verifica arità e ridefinizioni di nomi, prima dell'analisi delle espressioni.
Il suggerimento del tipo risultato è noto anche prima della visita degli argomenti.
Il contesto dell'argomento usa il suo suggerimento intero, se presente; altrimenti la destinazione.
Il postordine esistente verifica prima l'argomento e poi il tipo della conversione.
Un argomento non intero genera E0215; void e nomi non risolti seguono le regole esistenti di soppressione degli errori a cascata.
Il runtime usa le azioni Call già presenti e converte il valore calcolato una sola volta.
Check_integer_result verifica il risultato nell'intervallo del tipo intero richiesto; E0403 segnala valore non rappresentabile.
Le chiamate runtime sono raccolte nel modulo privato execution/calls, senza cambiare l'AST.
Nessun nuovo stack, passaggio ricorsivo o dipendenza esterna.

## Confini
Nessuna valutazione costante delle conversioni in check; controllati staticamente solo i letterali.
Float/double, testo verso numero e gestione recuperabile degli errori restano fuori da questa tappa.
Le conversioni sono riconosciute internamente; non cambia la firma delle API pubbliche di analisi/run.
Il catalogo pubblico SemanticError aggiunge ReservedConversionName, E0219.
Ricerca e approvazione: decisione 025; regole CAST-001..010 nella specifica delle variabili.
- [Esiti e limiti delle verifiche](verification_report.md).
