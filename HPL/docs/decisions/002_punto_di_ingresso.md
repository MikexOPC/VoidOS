# 002: punto di ingresso

Stato: adottata per le regole ENTRY-001, ENTRY-002 ed ENTRY-003.
Data: 2026-10-14.

## Contesto
L'utente sceglie int main come ingresso e function per le altre funzioni.
Accetta return 0 esplicito e risultato implicito 0 alla fine di main.
Serve un comportamento definito per il completamento normale del programma.

## Confronto
C++ richiede main con risultato int nell'ambiente ordinario.
Arrivare alla fine equivale a un return con valore 0.
Questo riduce il codice necessario nel caso di successo.
Rust permette un risultato che implementa Termination, incluso il risultato unitario.
Il meccanismo consente più forme di risultato e richiede regole di conversione.
Go usa main senza parametri né risultati; il suo ritorno conclude il programma.
Il codice di uscita non è espresso come risultato della funzione main.
I motivi storici e i rimpianti degli autori non sono verificati dalle fonti consultate.
I compromessi sopra sono valutazioni progettuali, non problemi misurati dai nostri test.

## Decisione
Usare la forma int main scelta dall'utente, con successo implicito 0 alla fine.
Non estendere questa eccezione alle funzioni ordinarie.
Non inferire da questa scelta politiche di thread, cleanup, ABI o codici non zero.
Non introdurre un'operazione di uscita globale come parte di questa decisione.

## Conseguenze
Problema risolto: significato del completamento normale del punto di ingresso.
Beneficiari: chi scrive programmi eseguibili e chi implementa l'esecutore.
Costo: un caso specifico per main e test sul controllo del flusso.
Reversibilità: modificarlo in futuro cambia il significato dei programmi senza return.
Il supporto ai kernel richiederà un contratto di ingresso separato.

## Fonti
- [C++: main e ritorno implicito](https://eel.is/c++draft/basic.start.main).
- [Rust: funzioni main](https://doc.rust-lang.org/reference/crates-and-source-files.html#main-functions).
- [Go: esecuzione](https://go.dev/ref/spec#Program_execution).

## Confini
Non implementa feature, non aggiunge dipendenze e non modifica la bozza dell'utente.
Test e benchmark non sono ancora eseguibili: manca la grammatica completa.
