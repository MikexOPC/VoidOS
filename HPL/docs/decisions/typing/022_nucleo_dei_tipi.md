# 022: nucleo bool, i16 e i64

Stato: regole approvate esplicitamente dall'utente il 2026-10-15.

## Confronto
Rust inferisce i letterali interi dal contesto e usa i32 quando il contesto non basta.
Go mantiene costanti non tipate, adattabili se rappresentabili; le costanti hanno precisione arbitraria.
Zig distingue comptime_int e interi concreti, con risoluzione dei tipi nel contesto.
HPL sceglie un insieme più piccolo: i16 predefinito e letterali contestuali rappresentabili.
Non introduce costanti arbitrarie, esecuzione a compilazione o promozioni implicite.
La flessibilità dei letterali non modifica il tipo di variabili già dichiarate.
Problemi storici e rimpianti non verificati; nessuna attribuzione agli autori.

## Regole approvate
Bool, i16 e i64 nel primo controllo; int è equivalente a i16.
Assegnazioni, argomenti e risultati richiedono il tipo dichiarato, senza conversioni implicite.
Letterali interi del tipo atteso se rappresentabili; senza contesto usano i16.
Aritmetica solo su interi dello stesso tipo; == e != su valori dello stesso tipo.
Confronti ordinati solo su interi dello stesso tipo; logici solo bool.
Gli altri tipi previsti restano da completare, senza rimuoverli dal progetto.

## Implementazione
Contesto da dichiarazione, riassegnazione, parametro, risultato e operandi tipati.
Per operandi, scegliere il contesto intero esterno; altrimenti l'operando tipato; infine i16.
Due passaggi iterativi per espressione: suggerimenti dei tipi e verifica contestuale.
Controllare la magnitudine del letterale con segno unario separato, inclusi i minimi negativi.
Riutilizzare una tabella delle firme presa in prestito; firme duplicate restano non verificabili.
E0215 incompatibilità, E0216 operatore, E0217 letterale fuori intervallo, E0218 void come valore.
Espressioni errate diventano non verificabili, evitando errori a cascata.

## Costi e confini
Costo O(n log n) con tabelle dei nomi; memoria O(n), limitata dai nodi del parser.
Benchmark chiamate: aumenti oltre 10% sui carichi piccoli, accettati per la nuova analisi obbligatoria.
Anche il parser invariato varia sensibilmente; non attribuire miglioramenti o regressioni ai soli tipi.
Misure in compiler/semantic_analysis/typing/verification.md.
Nessuna dipendenza, unsafe, modifica AST o API pubblica.
Beneficiari: autori di funzioni e variabili; nuove regole di compatibilità richiedono nuova decisione.
Tipi non completati, print e conversioni restano differiti; nessuna conversione nuova è certificata.
Non valuta aritmetica costante, overflow di operazioni o divisione per zero: serve l'esecutore.

## Fonti
- [Rust: letterali](https://doc.rust-lang.org/reference/expressions/literal-expr.html).
- [Go: costanti](https://go.dev/ref/spec#Constants).
- [Zig: tipi](https://ziglang.org/documentation/0.17.0/#Primitive-Types).
