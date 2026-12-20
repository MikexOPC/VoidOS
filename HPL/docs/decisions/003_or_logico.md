# 003: OR logico con cortocircuito

Stato: adottata su richiesta dell'utente.
Data: 2026-10-14.

## Contesto
L'utente ha scelto operatori aritmetici, confronti e &&, poi ha approvato ||.
La proposta approvata usa operandi bool, cortocircuito e precedenza sotto &&.

## Confronto studiato
Rust usa || su bool con valutazione condizionale del destro.
Go definisce || per booleani, con il destro valutato solo quando necessario.
C++ applica al || incorporato conversioni contestuali a bool e cortocircuito.
Problema comune risolto: combinare alternative evitando valutazioni non necessarie.
Differenza rilevante: accettare solo bool oppure consentire conversioni contestuali.
Le fonti specificano il comportamento, non dimostrano i motivi storici degli autori.
Rimpianti ufficiali non verificati; nessuno viene attribuito.
Per noi le conversioni aggiungono regole implicite e complessità diagnostica.
Il cortocircuito richiede controllo del flusso, non una valutazione anticipata di entrambi.

## Decisione
Adottare || per operandi bool con risultato bool e cortocircuito da sinistra.
Attribuire a && precedenza maggiore di ||; permettere parentesi di raggruppamento.
Non approvare ! o conversioni numeriche a bool come conseguenza di questa scelta.

## Conseguenze
Problema risolto: esprimere condizioni alternative senza duplicare i rami.
Beneficiari: autori dei programmi che usano condizioni e cicli.
Costo: una regola del parser e rami condizionali nell'interprete e nel backend.
Test necessari: tabella dei risultati, tipi, precedenza ed effetti saltati nel destro.
Reversibilità: cambiare il cortocircuito modifica gli effetti dei programmi esistenti.
Non è un'ottimizzazione opzionale; ogni esecutore deve preservare il comportamento.

## Fonti
- [Rust: operatori booleani](https://doc.rust-lang.org/reference/expressions/operator-expr.html#lazy-boolean-operators).
- [Go: operatori logici](https://go.dev/ref/spec#Logical_operators).
- [C++: OR logico](https://eel.is/c++draft/expr.log.or).

## Confini
Nessun codice o dipendenza aggiunta; test e benchmark attendono l'implementazione.
