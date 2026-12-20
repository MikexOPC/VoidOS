# 013: regole minime per l'implementazione

Stato: approvate dall'utente il 2026-10-14 tramite risposta esplicita.

## Contesto
Servono regole definite per iniziare lexer e parser senza scelte semantiche implicite.
La conferma integra le decisioni precedenti, senza rimuovere gli obiettivi del progetto.

## Decisione
Sorgenti UTF-8 e identificatori ASCII con lettere, cifre e underscore.
Il primo carattere del nome non è una cifra.
Commenti // e /* */ non annidati; ; dopo le istruzioni.
Variabili inizializzate alla dichiarazione.
Valutazione da sinistra a destra e precedenze aritmetiche usuali.
Divisione intera troncata verso zero; divisione per zero come errore.
Void è la parola definitiva per funzioni senza risultato.
Una funzione con risultato deve restituire un valore nei percorsi che terminano.
La fine implicita di main resta l'eccezione già approvata nella decisione 002.

## Confronto e conseguenze
Per il lessico: confronto Rust, Go e Lua nella decisione 012.
Per funzioni e ritorni: confronto Rust, Go, Zig e C++ nelle decisioni 006 e 007.
Per numeri e conversioni: confronto Rust, Go e Zig nelle decisioni 008 e 011.
Problema risolto: prerequisiti espliciti per la prima implementazione.
Beneficiari: autori dei programmi e implementatori del compilatore.
Costo: verifica del controllo del flusso e errori numerici nelle fasi successive.
Reversibilità: modifiche richiedono nuova decisione e aggiornamento della grammatica.
L'approvazione delle regole non implica che siano tutte implementate in questo intervento.

## Fonti
- [Lessico: decisione 012](012_lexer_iterativo.md).
- [Funzioni: decisione 006](../functions/006_dichiarazione_del_risultato.md).
- [Return: decisione 007](../functions/007_ritorno_senza_valore.md).
- [Conversioni: decisione 008](../variables/008_tipi_fissi_e_conversioni.md).
- [Overflow: decisione 011](../operators/011_overflow_controllato.md).

## Confini
La grammatica iniziale copre il lessico; la grammatica del parser deve ancora essere completata.
Stringhe decodificate, import, classi e modello della memoria restano da specificare.
