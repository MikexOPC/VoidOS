# Incremento come istruzione

## Scopo e stato
Registrare l'approvazione dell'utente per nome++ come incremento di uno.
Specifica parziale, non implementata; accordo del 2026-10-14.

## Regole approvate
- INCREMENT-001: nome++; aumenta di uno il valore della variabile indicata.
- INCREMENT-002: l'effetto sul valore equivale a let nome = nome + 1;.
- INCREMENT-003: l'incremento non produce un valore utilizzabile in un'espressione.
- INCREMENT-004: la forma prefissa ++nome non è ammessa.
- INCREMENT-005: nome++ è ammesso come aggiornamento del for.
- INCREMENT-006: l'incremento conserva il tipo della variabile.
Il terminatore dell'istruzione isolata è ;.
Nell'aggiornamento del for non si aggiunge un ; prima della parentesi finale.

## Funzionamento
L'operazione legge il valore attuale e aggiorna la stessa variabile.
Non richiede let prima del nome.
Il vincolo const si applica anche all'incremento.
I valori letti dall'incremento non sono semplicemente sostituiti senza lettura.

## Requisiti di verifica
- Variabile con valore 0: dopo incremento il valore è 1.
- Const: incremento rifiutato come modifica non consentita.
- Incremento usato come argomento di funzione: rifiutato.
- Incremento usato come valore assegnato: rifiutato.
- Forma prefissa: rifiutata.
- Aggiornamento del for: ammesso quando la grammatica del ciclo è definita.
Codici diagnostici e casi eseguibili seguono l'implementazione della grammatica.

## Confini
Non introduce decremento -- o assegnazioni composte come +=.
Restano aperti tipi numerici ammessi; l'overflow intero produce errore.
Non introduce incremento di puntatori, campi, array o sovraccarico degli operatori.
Graffe obbligatorie e condizioni bool sono approvate nelle regole del controllo del flusso.

## Motivazione
- [Decisione 009](../../decisions/operators/009_incremento_come_istruzione.md).
