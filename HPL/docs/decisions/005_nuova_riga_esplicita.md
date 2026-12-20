# 005: nuova riga esplicita in print

Stato: adottata per il comportamento di nuova riga, non per tutti i formati proposti.
Data: 2026-10-14.

## Contesto
L'utente propone print con stringa di formato in stile C.
Conferma che print non aggiunge una nuova riga automaticamente.

## Confronto
Rust distingue print, senza nuova riga aggiunta, da println.
Go distingue Printf, guidato dal formato, da Println, che aggiunge una nuova riga.
Python print aggiunge per default una nuova riga e consente di modificare end.
Le soluzioni distinguono terminazione esplicita e terminazione automatica configurabile.
Per il progetto la scelta esplicita rende naturale comporre testo con più chiamate.
Il costo per l'utente è dover richiedere la nuova riga nel testo.
Le fonti documentano i comportamenti; motivi storici e rimpianti non sono verificati.
I compromessi indicati sono valutazioni progettuali.

## Decisione
Non aggiungere una nuova riga automaticamente in print.
Interpretare \n nella stringa come richiesta di nuova riga.
Non introdurre println o un parametro end con questa decisione.
Non approvare implicitamente gli altri segnaposto o i controlli sui tipi proposti.

## Conseguenze
Problema risolto: distinguere stampa di testo e terminazione della riga.
Beneficiari: autori di messaggi, prompt e output composto.
Costo: gestione dell'escape e verifiche dell'output esatto.
Reversibilità: aggiungere una nuova riga automatica cambierebbe l'output dei programmi.
La politica di buffering resta separata dalla terminazione delle righe.

## Fonti
- [Rust: print](https://doc.rust-lang.org/std/macro.print.html).
- [Go: fmt](https://pkg.go.dev/fmt).
- [Python: print](https://docs.python.org/3/library/functions.html#print).

## Confini
Nessuna libreria o implementazione aggiunta; test e benchmark non eseguibili ora.
