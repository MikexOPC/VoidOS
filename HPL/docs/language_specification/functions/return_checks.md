# Controlli sulla forma del return

## Scopo
Applicare la distinzione approvata tra funzioni ordinarie void e funzioni con risultato.

## Funzionamento
RETURN-001: una funzione ordinaria void ammette return; oppure fine del corpo.
RETURN-002: return espressione; in una funzione ordinaria void produce E0209.
RETURN-003: un return esplicito in una funzione ordinaria con risultato richiede un'espressione.
RETURN-004: return; in una funzione ordinaria con risultato produce E0210.
Queste regole valgono anche dentro blocchi, condizioni e cicli annidati.
La firma consultata è sempre quella della funzione che contiene il return.
L'intervallo evidenziato comprende l'istruzione return e il suo punto e virgola.

## Esempi validi
function void saluta() { return; }
function void saluta() {}
function numero(): i16 { return 1; }
Esempio verificato con check: examples/semantic_analysis/function_returns.hpl.

## Esempi non validi
function void saluta() { return 1; } -> E0209.
function numero(): i16 { return; } -> E0210.
Fixture CLI: tests/end_to_end/fixtures/invalid_return.hpl.

## Confini
Tipi bool e interi verificati secondo ../variables/primitive_types.md; percorsi in return_paths.md.
Non verifica codice irraggiungibile né esegue ritorni, cleanup o chiamate.
Int main mantiene la fine implicita equivalente a return 0;.
Il return senza valore in main non è ancora specificato né certificato dal controllo.
