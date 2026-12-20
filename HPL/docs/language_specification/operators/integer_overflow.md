# Overflow degli interi

## Scopo e stato
Registrare l'errore su overflow approvato dall'utente il 2026-10-14.
Specifica parziale, non implementata.

## Regole approvate
- OVERFLOW-001: un risultato aritmetico intero fuori dall'intervallo del tipo produce errore.
- OVERFLOW-002: non si applica un ritorno automatico al limite opposto dell'intervallo.
L'incremento mantiene l'equivalenza sul valore con l'addizione di uno.

## Requisiti di verifica
- Addizione di 1 al massimo i16: errore.
- Sottrazione di 1 al minimo i16: errore.
- Calcolo entro l'intervallo: risultato esatto.
- Incremento al massimo del tipo ammesso: errore.
I casi sono requisiti, non test già eseguibili.

## Confini
Restano codici diagnostici e propagazione degli errori rilevati a runtime.
Le espressioni note staticamente richiedono diagnostica prima dell'esecuzione.
Non approva automaticamente divisione per zero, catalogo completo dei tipi o negazione !.

## Motivazione
- [Decisione 011](../../decisions/operators/011_overflow_controllato.md).
