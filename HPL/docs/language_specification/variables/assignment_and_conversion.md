# Riassegnazione e conversioni

## Scopo e stato
Registrare le regole approvate il 2026-10-14.
Let, const, bool, interi e string e conversioni intere verificati; conversioni decimali ancora future.

## Regole approvate
- VARIABLE-001: il tipo della variabile è fisso dopo la dichiarazione.
- VARIABLE-002: let nome = espressione; riassegna una variabile esistente.
- VARIABLE-003: la riassegnazione è ammessa anche nella funzione della dichiarazione.
- VARIABLE-004: una dichiarazione const impedisce la modifica della variabile.
- VARIABLE-005: una modifica a const produce un errore di compilazione.
- VARIABLE-006: un valore iniziale sostituito senza lettura produce un warning.
- VARIABLE-007: il warning non impedisce la compilazione.
- VARIABLE-008: l'accesso da altri file deve rispettare la visibilità.
- CONVERSION-001: le conversioni numeriche sono esplicite, nella forma tipo(valore).
- CONVERSION-002: int(valore) produce un i32; double(valore) produce un double.
- CONVERSION-003: la conversione non cambia il tipo della variabile sorgente.
- CONVERSION-004: decimale verso intero tronca verso zero.
- CONVERSION-005: risultato fuori intervallo, infinito o NaN verso intero produce errore.
- CONVERSION-006: la conversione verso float può perdere precisione.

## Funzionamento
Per mantenere un risultato di tipo diverso si dichiara una variabile di quel tipo.
Let non è una dichiarazione e non seleziona un nuovo tipo tramite il valore assegnato.
Il warning riguarda il flusso dei valori, non semplicemente righe consecutive.
Spostare una modifica in un altro file non cambia le garanzie di sicurezza.
Il controllo di intervallo considera il risultato troncato nella conversione verso intero.

## Requisiti di verifica
- Self-hosted: E0215 identifica tipi incompatibili nei valori locali iniziali e riassegnati.
- `int numero = "testo";` deve fallire con E0215 sul valore stringa.
- `bool pronto = false; let pronto = 1;` deve fallire con E0215 sul valore intero.
- `int numero = 1; let numero = 2;` mantiene il tipo ed è valido.
- Copertura corrente e limiti numerici sono registrati nella decisione 053.
- Variabile modificabile: let aggiorna il valore mantenendo il tipo.
- Const: tentativo di modifica rifiutato.
- Valore iniziale sostituito senza lettura: warning, compilazione consentita.
- Valore letto prima della modifica: nessun warning per quel caso.
- Conversione di 12.9 verso int: risultato 12.
- Conversione di -12.9 verso int: risultato -12.
- Conversione di 3000000000.5 verso int: errore, poiché il risultato non entra in i32.
- Conversione di infinito o NaN verso intero: errore.
Sono requisiti di test, non programmi eseguibili verificati.

## Confini
Restano aperti codici diagnostici e modo di propagare gli errori di conversione.
Errori valutabili staticamente e valori noti solo a runtime richiedono trattamenti distinti.
Restano aperti ampiezza e arrotondamento di float/double.
Conversioni fra interi: [regole approvate e implementate](integer_conversions.md).
Non sono introdotte conversioni implicite o conversioni fra numeri e bool.
Non si definisce immutabilità profonda per strutture, classi o riferimenti const.
La forma esatta per assegnare campi, array o elementi importati resta aperta.

## Motivazione
- [Decisione 008](../../decisions/variables/008_tipi_fissi_e_conversioni.md).
