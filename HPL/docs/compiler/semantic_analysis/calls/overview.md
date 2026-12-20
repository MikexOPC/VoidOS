# Risoluzione delle chiamate

## Scopo
Descrivere la verifica delle funzioni ordinarie e i suoi risultati.

## Funzionamento
Function_calls costruisce la tabella delle firme prima di visitare le chiamate in arena.
Un nome ambiguo resta senza firma; si evita così una scelta arbitraria.
Il resolver usa la stessa tabella per tipi di argomenti e risultati, senza copiare le funzioni.
Diagnostiche aggiunte al flusso comune e ordinate alla fine per posizione nel sorgente.
Il controllo non richiama la funzione e non usa ricorsione.

## Confini
Certifica argomenti e risultati solo nel nucleo bool e interi.
Non certifica chiamate speciali, import o collisioni con variabili.
Specifica in language_specification/functions/function_calls.md; ricerca nella decisione 021.

## Verifiche
- [Risultati e limiti](verification.md).
