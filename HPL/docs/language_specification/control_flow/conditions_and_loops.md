# Condizioni e cicli

## Scopo e stato
Registrare le regole approvate il 2026-10-14; nessuna implementazione esistente.

## Regole approvate
- CONTROL-001: if, else if e while racchiudono la condizione in parentesi tonde.
- CONTROL-002: il corpo di if, else if, else, while e for richiede parentesi graffe.
- CONTROL-003: ogni condizione deve avere tipo bool, senza conversione numerica implicita.
- CONTROL-004: for ha inizializzazione, condizione e aggiornamento separati da due ;.
- CONTROL-005: break; esce dal ciclo più interno della funzione corrente.
- CONTROL-006: continue; salta il resto del corpo del ciclo più interno.
- CONTROL-007: nel while, continue torna alla verifica della condizione.
- CONTROL-008: nel for, continue esegue l'aggiornamento e poi verifica la condizione.
- CONTROL-009: break e continue fuori da un ciclo producono errore di compilazione.
- CONTROL-010: la variabile dichiarata nell'intestazione del for è visibile solo nel ciclo.
- CONTROL-011: non sono previste uscite etichettate verso cicli esterni nella prima versione.

## Funzionamento
If verifica la condizione e seleziona il primo ramo applicabile.
While verifica la condizione prima di ogni esecuzione del corpo.
For esegue l'inizializzazione una volta e verifica la condizione prima del corpo.
Dopo il normale completamento del corpo di for esegue l'aggiornamento.
Break non esegue l'aggiornamento del ciclo che abbandona.
Return mantiene le sue regole e non diventa continue o break.
La variabile del for è disponibile nella condizione, nel corpo e nell'aggiornamento.
Dopo il ciclo il suo nome non identifica più quella dichiarazione.
Se esiste un'altra dichiarazione esterna, la sua risoluzione dipende dalle regole di scope.

## Requisiti di verifica
- Self-hosted: gli if costanti verificano staticamente entrambi i rami (057).
- Un move nel ramo if(false) conserva la disponibilità esterna del valore.
- Self-hosted: `if (1) {}` produce E0207 sul valore intero.
- Self-hosted: `while ("testo") {}` produce E0207 sulla stringa.
- Self-hosted: la condizione for richiede bool nei percorsi analizzati (055).
- Condizione int: errore; confronto booleano: accettato.
- Corpo senza graffe: errore, anche con una sola istruzione.
- Continue nel for: aggiornamento eseguito prima della condizione successiva.
- Break nel for: aggiornamento non eseguito.
- Cicli annidati: break e continue agiscono su quello più interno.
- Fuori da un ciclo: break e continue rifiutati.
- Uso della variabile del for dopo il ciclo: errore se non esiste altro nome visibile.
I casi sono requisiti di test, non programmi eseguibili già verificati.

## Confini
Restano parti facoltative del for, forme di aggiornamento ammesse e scope generale.
Restano codici diagnostici, limiti di esecuzione e gestione delle risorse allo scope exit.
Non introduce do-while, range, iteratori o dichiarazioni dentro condizioni.

## Motivazione
- [Decisione 010](../../decisions/control_flow/010_condizioni_e_cicli.md).
