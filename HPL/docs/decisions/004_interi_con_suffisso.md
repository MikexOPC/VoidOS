# 004: interi con suffisso nella dichiarazione

Stato: adottata per default i16 e suffisso esplicito nelle variabili e nei parametri.
Data: 2026-10-14.

## Contesto
L'utente sceglie int come dichiarazione familiare e i16 come tipo predefinito.
Vuole selezionare altre dimensioni con int nome: i64.
Conferma la stessa forma nei parametri delle funzioni.

## Confronto
Rust fornisce interi con dimensioni esplicite e tipi legati alla dimensione del puntatore.
Go distingue interi di dimensione esplicita da int e uint dipendenti dall'implementazione.
Zig permette tipi interi con numero di bit esplicito, anche oltre le dimensioni usuali.
Questi approcci rendono esprimibili diversi requisiti di intervallo e rappresentazione.
Per noi il default dipendente dal target renderebbe meno uniforme l'intervallo di int.
Dimensioni arbitrarie aumenterebbero il lavoro iniziale del controllo dei tipi e backend.
Le fonti descrivono le regole; motivi storici e rimpianti non sono verificati.
I costi sopra sono valutazioni progettuali, non misure comparative.

## Decisione
int senza suffisso significa i16, indipendentemente dal target.
Il suffisso dopo il nome sceglie il tipo; i64 è esplicitamente concordato.
Applicare la regola alle variabili e ai parametri.
Non fissare implicitamente tutto il catalogo di tipi, conversioni o overflow.
Non introdurre let per dichiarare interi.

## Conseguenze
Problema risolto: dichiarazioni semplici con scelta esplicita della dimensione.
Beneficiari: autori di programmi con requisiti di intervallo e memoria.
Costo: suffisso opzionale nel parser e risoluzione del default nell'analisi semantica.
Rischio: i16 ha un intervallo piccolo; gli utenti dovranno scegliere dimensioni maggiori.
Una dimensione minore non garantisce automaticamente prestazioni migliori.
Reversibilità: cambiare il default modifica intervalli e compatibilità dei programmi.
Le ABI esterne e i codici di uscita del processo richiedono regole separate.

## Fonti
- [Rust: tipi numerici](https://doc.rust-lang.org/reference/types/numeric.html).
- [Go: tipi numerici](https://go.dev/ref/spec#Numeric_types).
- [Zig: tipi primitivi](https://ziglang.org/documentation/master/#Primitive-Types).

## Confini
Nessuna dipendenza o implementazione aggiunta; test e benchmark non applicabili ora.
