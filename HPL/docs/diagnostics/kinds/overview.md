# Categorie diagnostiche

## Scopo
Separare i cataloghi interni degli errori semantici, di output, esecuzione e canali I/O.

## Funzionamento
Le categorie restituiscono codice, messaggio e suggerimento al renderer comune.
I tipi continuano a essere esportati da diagnostics, senza cambiare gli import esistenti.

## Confini
Non legge sorgenti né esegue programmi; nessuna dipendenza dalle fasi del compilatore.
