# Percorsi di ritorno

## Scopo e stato
Regole approvate il 2026-10-15 per funzioni ordinarie con risultato.
Implementare l'obbligo già approvato di restituire un valore nei percorsi che terminano.

## Regole
PATH-001: raggiungere la fine del corpo di una funzione con risultato produce E0211.
PATH-002: return interrompe il percorso; la sua forma è controllata separatamente.
PATH-003: un if con condizione non letterale considera entrambi i rami, incluso quello vuoto senza else.
PATH-004: true o false letterale seleziona il ramo raggiungibile.
PATH-005: un ciclo true completa normalmente solo se esiste un break raggiungibile del suo corpo.
PATH-006: un break di un ciclo interno non esce dal ciclo esterno.
PATH-007: un ciclo false non esegue il corpo; una condizione non letterale può consentire uscita.
PATH-008: istruzioni dopo return, break o continue non estendono quel percorso.
PATH-009: main e funzioni void possono raggiungere la fine del corpo.
Gli altri controlli continuano a verificare anche le istruzioni non raggiungibili.
Un return senza valore produce E0210, senza duplicare E0211 sullo stesso percorso.
E0211 evidenzia il blocco completo della funzione, dalla graffa iniziale a quella finale.

## Esempi validi
function numero(bool pronto): i16 { if (pronto) { return 1; } else { return 2; } }
function numero(): i16 { if (true) { return 1; } }
function attesa(): i16 { while (true) {} }
Fixture verificata: examples/semantic_analysis/return_paths.hpl.

## Esempi non validi
function numero(bool pronto): i16 { if (pronto) { return 1; } } -> E0211.
function attesa(): i16 { while (true) { break; } } -> E0211.
Fixture: tests/end_to_end/fixtures/missing_return.hpl.

## Funzionamento e confini
Analisi statica iterativa, senza eseguire espressioni o chiamate.
Solo i letterali bool sono condizioni note; costanti, confronti e operatori logici non vengono calcolati.
For ha inizializzazione e aggiornamento secondo la grammatica già approvata, senza return nell'intestazione.
La compatibilità bool e interi è verificata separatamente; terminazione delle chiamate non analizzata.
