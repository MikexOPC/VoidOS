# Punto di ingresso e funzioni

## Scopo e stato
Registrare le regole concordate con l'utente il 2026-10-14.
Specifica parziale: non è ancora una grammatica completa né codice implementato.

## Regole approvate
- ENTRY-001: la forma concordata del punto di ingresso è `int main() { ... }`.
- ENTRY-002: `return 0;` dentro main ne conclude l'esecuzione con codice di successo 0.
- ENTRY-003: raggiungere normalmente la fine di main equivale a restituire 0.
- ENTRY-004: una seconda definizione di int main nello stesso programma produce errore.
- ENTRY-005: il valore restituito da main, da 0 a 255, è il codice di uscita; altri valori danno E0409.
- FUNCTION-001: le altre funzioni si dichiarano con la parola `function`.
- FUNCTION-002: ogni parametro dichiara il tipo prima del nome.
- FUNCTION-003: la forma concordata dei parametri è `int primo, int secondo`.
- FUNCTION-004: è ammesso il suffisso, come in `int primo: i64, int secondo: i64`.

## Funzionamento
L'interprete e il backend dovranno applicare ENTRY-003 solo al punto di ingresso.
Il caso di completamento normale viene distinto da un errore di esecuzione.
Queste regole non introducono una funzione di uscita globale invocabile da ogni evento.
Il ritorno implicito di main non determina il risultato delle altre funzioni.

## Verifiche da realizzare dopo la grammatica
- Main termina normalmente senza return: risultato atteso 0.
- Main incontra return 0 prima della fine: le istruzioni successive non vengono eseguite.
- Una dichiarazione con due parametri di tipo int è riconosciuta dal parser.
- Una dichiarazione ordinaria usa function, senza int prima del nome della funzione.
I casi non validi e i codici diagnostici seguono le regole ancora da concordare.

## Confini
La forma del risultato è definita in [risultati delle funzioni](functions/return_declarations.md).
Restano aperti semantica dei return e passaggio per riferimento.
Non sono definiti ABI o comportamento dei thread alla chiusura; vedere la [decisione 034](../decisions/tooling/034_codice_di_uscita_e_limiti_da_cli.md).
Non sono definiti cleanup delle risorse, chiamate esplicite a main o ingresso freestanding.
Int senza suffisso indica i32; vedere [dichiarazioni intere](integer_declarations.md).
I casi sopra sono requisiti di test, non programmi eseguibili già verificati.

## Motivazione
- [Decisione 002](../decisions/002_punto_di_ingresso.md).
