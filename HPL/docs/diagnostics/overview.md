# Diagnostica

## Scopo
Produrre errori del lettore, lexer, parser e controlli semantici comprensibili e deterministici.

## Funzionamento
Ogni diagnostica contiene codice, messaggio, suggerimento e intervallo del sorgente.
I cataloghi semantici, di output e runtime vivono in kinds; re-export pubblici mantenuti.
Il renderer aggiunge file, riga, colonna e riga evidenziata quando il testo è disponibile.
Gli errori di apertura e UTF-8 hanno una posizione iniziale convenzionale senza testo disponibile.

## Confini
Sono presenti errori semantici su nomi, contesti, condizioni, return e chiamate.
Warning di riassegnazione e controllo completo dei tipi restano da implementare.

## Catalogo
- [Errori](error_catalog.md).
