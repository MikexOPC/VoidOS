# 021: risoluzione delle chiamate ordinarie

Stato: regole approvate esplicitamente dall'utente il 2026-10-15.

## Confronto e problema
Rust rende gli item visibili nell'intero modulo e vieta duplicati nello stesso namespace.
Go rende le funzioni di primo livello visibili nel package; le chiamate seguono la firma.
Lua associa funzioni a valori e adatta gli argomenti ai parametri, scartando o aggiungendo nil.
Rust e Go favoriscono controllo statico e firme esplicite; Lua privilegia chiamate flessibili.
HPL sceglie una tabella statica e un numero esatto di argomenti, senza overload.
Le differenze richiedono gestire ordine delle definizioni e argomenti mancanti senza ambiguità.
Motivi storici e rimpianti non verificati; nessuna attribuzione di problemi empirici.

## Decisione approvata
Funzioni ordinarie visibili nell'intero file, anche prima della definizione.
Consentite ricorsione diretta e reciproca; non eseguire chiamate durante check.
Ogni nome di funzione ordinaria ha una sola definizione; niente overload.
Le chiamate ordinarie devono fornire esattamente il numero di parametri dichiarato.
E0212: funzione duplicata; E0213: funzione non definita; E0214: numero di argomenti errato.
Un nome con più definizioni è ambiguo: evitare ulteriori errori di arità sulle sue chiamate.

## Implementazione e conseguenze
Tabella ordinata di nomi presi in prestito dal programma; nessuna copia delle firme.
Scansione iterativa delle espressioni in arena, incluse chiamate annidate e inizializzatori globali.
Controllare anche il codice irraggiungibile, entro il limite degli errori.
Costo O(n log n), spazio O(f) per f funzioni; nessuna dipendenza o API pubblica aggiunta.
Carico funzioni: aumenti 12-84% registrati e accettati per tabella e scansione obbligatorie.
Le oscillazioni anche del parser impediscono di isolare il costo; regressioni non escluse.
Misure in compiler/semantic_analysis/calls/verification.md.
Beneficiari: autori di funzioni e futuro controllo completo dei tipi.
Queste regole cambiano l'accettazione dei programmi: modifiche future richiedono nuova decisione.

## Confini
Non verificare ancora tipi di argomenti e risultati, collisioni variabili/funzioni o import.
Print, main e nomi int/i16/i64/float/double/bool restano esclusi dal controllo delle chiamate.
L'esclusione non riserva nomi, non certifica conversioni e non decide la ridefinizione di print.
Le definizioni ordinarie duplicate restano errori anche con nomi dal trattamento differito.

## Fonti verificate
- [Rust: scope degli item](https://doc.rust-lang.org/reference/names/scopes.html).
- [Go: scope](https://go.dev/ref/spec#Declarations_and_scope).
- [Go: chiamate](https://go.dev/ref/spec#Calls).
- [Lua: chiamate](https://www.lua.org/manual/5.4/manual.html#3.4.10).
