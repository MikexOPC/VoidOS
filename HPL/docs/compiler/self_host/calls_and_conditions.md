# Chiamate, condizioni e passaggio operativo

## Scopo
Estendere la parità self-hosted su CALL-004/005 e CONTROL-003.
Decisioni di riferimento 055 e 056 in docs/decisions/self_host.

## Funzionamento
FuncSig conserva nome, risultato, posizione dei parametri e numero.
La raccolta iniziale registra anche le funzioni definite dopo la chiamata.
L'emissione cerca la firma e legge progressivamente i tipi dei parametri.
E0213 identifica nomi assenti, E0214 arità errata, E0215 tipi identificabili incompatibili.
I prestiti usano il prefisso interno ref; passare un valore dove serve un prestito fallisce.
I prestiti int/i32 riconoscono l'alias; un argomento float rappresentato come double riceve fptrunc.
Ricorsione e chiamate annidate usano contesti separati per la lettura delle firme.
Le condizioni analizzate di if/while/for devono essere bool, altrimenti producono E0207.
Le diagnostiche mostrano posizione, sorgente, token sottolineato e suggerimento.
Gli errori impediscono la build prima del backend nativo.

## Verifiche
Scripts/self_host/test_calls_and_conditions.ps1 contiene nove negativi con output esatto.
Ogni negativo verifica anche build fallita e assenza di eseguibile.
Il positivo esegue forward call, ricorsione, riferimento mutabile e tre forme di condizione.
Verifica anche alias int/i32 nei prestiti e il valore trasmesso a un parametro float.
La suite è richiamata da scripts/test_self_host_parity.ps1 insieme alle regressioni precedenti.
Scripts/self_host/measure_check_calls.ps1 registra una prima baseline in benchmarks/results/self_host.

## Confini
Restano aperti tipi numerici completi, mutabilità dei prestiti, builtin e costruttori.
Le firme duplicate richiedono parità dedicata; la 057 verifica i rami if costanti.
Le chiamate usano ricerca lineare nella tabella delle funzioni come il percorso precedente.
Il costo totale può essere proporzionale a numero di chiamate per numero di funzioni.
Il benchmark corrente varia le chiamate, mantenendo fisso il numero di funzioni.
Il confronto storico e il picco di memoria richiedono ulteriori misure.
I criteri della 056 includono robustezza, ownership, diagnostiche e recovery ancora da completare.

## Revisione
- Nomi espliciti, soli separatori, nessuna dipendenza o unsafe aggiunti.
- Funzioni nuove sotto 30 righe, nuovi file sotto 150 righe e nuove cartelle sotto sei file.
- Funzioni e cartelle preesistenti oltre i limiti restano elencate nell'overview.
- Rimossa lookup_func_ret, sostituita dalla lettura della firma completa.
- Controlli costanti sui tipi identificabili; lettura parametri lineare nella firma.
- Test negativi su check/build, esecuzione positiva e ricerca con tre riferimenti presenti.
- Specifica, docs, sicurezza, changelog e decisioni aggiornati nello stesso intervento.
- Copertura strumentata e campagna di fuzzing ancora da eseguire.

## Esito della campagna
Bootstrap finale Stage 3 identico, prefisso SHA256 1AE24653F4785819, durata 58,96 s.
Suite finale completata in 60,16 s: 30 check, 9 confronti, 2 UI e 33 negativi check/build.
I negativi includono 16 assegnazioni, 8 return e 9 chiamate/condizioni.
Passano anche tre programmi positivi e due controlli di soppressione delle cascate.
Suite Rust completa: 728 passati con un test junction escluso come da handoff.
Dopo gli ultimi aggiustamenti int/i32 e float, ripetuto il test self-hosted Rust: 1/1.
Fmt, Clippy all-targets -D warnings e whitespace con cr-at-eol superati.
Warning ambientali della cache incrementale sugli hard link presenti.
Baseline finale su 100/1000/5000 chiamate: mediane 60,97/233,64/1524,24 ms.
Campioni e SHA256 del compilatore in benchmarks/results/self_host/20261219_210443_check_calls.json.
La misura include avvio del processo; manca il confronto con una versione precedente.
