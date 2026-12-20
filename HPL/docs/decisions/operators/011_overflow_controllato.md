# 011: overflow controllato

Stato: approvata dall'utente.
Data: 2026-10-14.

## Contesto
L'utente approva un errore se un calcolo supera l'intervallo del tipo.
Chiede di preservare le basi concordate e mantenere semplice la sintassi.

## Confronto
Rust controlla l'overflow secondo impostazioni di compilazione documentate.
Go definisce overflow interi senza panic, con regole di rappresentazione.
Zig distingue operazioni normali con verifiche di sicurezza da operazioni wrapping esplicite.
Per noi risultati silenziosamente alterati ostacolano l'obiettivo di prevedibilità.
La scelta controllata richiede verifiche e un percorso di errore nell'esecutore.
Motivazioni storiche e rimpianti ufficiali non verificati; non ne attribuiamo.
I compromessi sono valutazioni progettuali, non benchmark comparativi.

## Decisione
Segnalare overflow interi come errore; non introdurre wrapping implicito.
Mantenere il comportamento indipendente dal livello di ottimizzazione.
Non aggiungere sintassi di wrapping o saturazione nella prima versione.

## Conseguenze
Problema risolto: calcoli interi fuori intervallo senza risultati impliciti sorprendenti.
Beneficiari: autori dei programmi e implementatori dei controlli di correttezza.
Costo: controlli dove l'assenza di overflow non è dimostrata staticamente.
Reversibilità: cambiare politica modifica il risultato dei programmi.
Diagnostica statica ed errori runtime richiedono meccanismi diversi da definire.

## Fonti
- [Rust: overflow](https://doc.rust-lang.org/reference/expressions/operator-expr.html#overflow).
- [Go: overflow](https://go.dev/ref/spec#Integer_overflow).
- [Zig: overflow](https://ziglang.org/documentation/master/#Integer-Overflow).

## Confini
Non aggiunge codice, dipendenze o altre regole numeriche per analogia.
Test e benchmark non eseguibili ora.
