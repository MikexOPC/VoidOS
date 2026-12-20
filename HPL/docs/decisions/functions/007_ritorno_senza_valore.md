# 007: ritorno senza valore

Stato: adottata su conferma dell'utente.
Data: 2026-10-14.

## Contesto
L'utente approva l'uscita anticipata con return; e la fine del corpo senza return.
Entrambe le forme riguardano funzioni prive di risultato.
La parola void resta candidata secondo la decisione 006.

## Confronto
Rust usa return con espressione opzionale e trasferisce il controllo al chiamante.
Go permette return senza risultati nelle funzioni che non dichiarano risultati.
C++ permette return senza operando nelle funzioni void e ritorno alla fine del corpo.
Le differenze includono tipo unitario, risultati multipli e significato di void.
Per il progetto serve soltanto un trasferimento esplicito o naturale al chiamante.
Il costo è propagare il ritorno anche attraverso blocchi e cicli annidati.
Le fonti descrivono le regole; motivi storici e rimpianti non verificati.

## Decisione
Accettare return; in una funzione senza risultato.
Tornare al chiamante quando tale funzione raggiunge normalmente la fine del corpo.
Non eseguire le istruzioni successive al ritorno nella stessa chiamata.
Non interpretare return; come uscita globale dal programma.
Non estendere queste regole alle funzioni con risultato o al caso speciale main.

## Conseguenze
Problema risolto: interrompere una funzione senza produrre un valore.
Beneficiari: chi scrive condizioni di uscita anticipata e procedure.
Costo: gestione del controllo del flusso e test su blocchi annidati.
Reversibilità: modificare queste regole altera il comportamento dei programmi.
Cleanup, codici diagnostici e parola definitiva senza risultato restano separati.

## Fonti
- [Rust: return](https://doc.rust-lang.org/reference/expressions/return-expr.html).
- [Go: return](https://go.dev/ref/spec#Return_statements).
- [C++: return](https://eel.is/c++draft/stmt.return).

## Confini
Nessun codice o dipendenza aggiunta; test e benchmark non eseguibili ora.
