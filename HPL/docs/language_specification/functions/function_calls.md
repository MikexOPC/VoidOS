# Chiamate alle funzioni ordinarie

## Scopo e stato
Regole approvate il 2026-10-15 per il singolo file analizzato da check.

## Funzionamento
CALL-001: una funzione ordinaria è visibile anche prima della sua definizione.
CALL-002: sono consentite ricorsione diretta e reciproca, senza eseguire chiamate durante check.
CALL-003: definire due funzioni ordinarie con lo stesso nome produce E0212 sulla seconda definizione.
CALL-004: chiamare una funzione ordinaria non definita produce E0213 sulla chiamata completa.
CALL-005: il numero degli argomenti deve coincidere con il numero dei parametri; altrimenti E0214.
CALL-006: niente overload, parametri opzionali o argomenti variabili per le funzioni ordinarie.
Il controllo vale anche negli inizializzatori globali e nelle istruzioni non raggiungibili.
Se una firma è duplicata non si aggiungono errori di arità per quel nome ambiguo.
Ogni chiamata annidata viene verificata separatamente; resta attivo il limite degli errori.

## Esempi validi
int main() { saluta(); } function void saluta() {}
function numero(int valore): i16 { return numero(valore); }
Fixture: examples/semantic_analysis/function_calls.hpl.

## Esempi non validi
int main() { inesistente(); } -> E0213.
function void saluta(int valore) {} int main() { saluta(); } -> E0214.
function void saluta() {} function void saluta() {} -> E0212.
Fixture CLI: tests/end_to_end/fixtures/invalid_call.hpl.

## Confini
Il self-hosted controlla nomi, arità e tipi identificabili nei percorsi analizzati (055).
Le limitazioni numeriche della 053 e la mutabilità dei prestiti restano aperte.
Builtin, costruttori, duplicati e rami saltati richiedono ancora parità dedicata.
Argomenti e risultati bool e interi seguono variables/primitive_types.md nella cartella superiore.
Tipi non completati e collisioni con variabili restano non certificati.
Print è verificato secondo first_execution.md; main e conversioni restano differiti.
L'esclusione non autorizza conversioni nuove o ridefinizioni di print.
Le conversioni non definite qui non sono certificate dal successo di check.
Moduli, overload, argomenti nominati e funzioni come valori non sono introdotti.
