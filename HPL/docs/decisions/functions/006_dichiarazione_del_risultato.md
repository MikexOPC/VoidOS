# 006: dichiarazione del risultato delle funzioni

Stato: posizione approvata; parola void candidata.
Data: 2026-10-14.

## Contesto
L'utente conferma : tipo dopo i parametri per funzioni con risultato.
Per assenza di risultato sceglie un indicatore prima del nome, proponendo void.

## Confronto
Rust dichiara il risultato con -> tipo; se omesso il risultato è unitario.
Go dichiara risultati dopo i parametri e permette di ometterli quando assenti.
Zig dichiara il risultato dopo i parametri, usando void per assenza di valore.
Le forme espongono il contratto senza richiedere inferenza dal corpo.
Il costo della nostra forma è distinguere posizione del tipo e indicatore senza risultato.
Le fonti non documentano rimpianti ufficiali su queste scelte; non ne attribuiamo.
Motivazioni storiche non verificate; i compromessi sono valutazioni progettuali.

## Decisione
Usare il suffisso : tipo per risultati con valore, come richiesto dall'utente.
Registrare la forma senza risultato con indicatore prima del nome.
Non fissare la parola void prima della conferma: l'utente ammette un'altra parola.
Non decidere implicitamente la semantica dei return o il completamento del corpo.

## Conseguenze
Problema risolto: dichiarazione esplicita del contratto di risultato.
Beneficiari: chi scrive, legge e verifica chiamate di funzione.
Costo: due forme sintattiche e diagnostica per combinazioni incompatibili.
Reversibilità: cambiare le posizioni rompe le dichiarazioni esistenti.
La firma dichiarata permette controlli senza dedurre il risultato dal corpo.

## Fonti
- [Rust: funzioni](https://doc.rust-lang.org/reference/items/functions.html).
- [Go: tipi funzione](https://go.dev/ref/spec#Function_types).
- [Zig: funzioni](https://ziglang.org/documentation/master/#Functions).

## Confini
Nessuna implementazione o dipendenza aggiunta; test e benchmark non eseguibili ora.
