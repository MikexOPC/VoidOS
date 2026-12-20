# Output formattato

## Scopo e stato
Registrare la forma di print proposta dall'utente e il terminatore concordato.
Regole iniziali approvate il 2026-10-14; primo esecutore e formati approvati il 2026-10-15.

## Regole approvate
- OUTPUT-001: il nome concordato è print; ptint nell'esempio è trattato come refuso.
- OUTPUT-002: la chiamata usa una stringa di formato seguita dagli argomenti.
- OUTPUT-003: print non aggiunge automaticamente una nuova riga.
- OUTPUT-004: la sequenza di escape \n nella stringa richiede una nuova riga.
L'esempio dell'utente usa %s per nome e %d per anni.
%d accetta qualsiasi tipo intero; %s espressioni string; %% stampa un percento senza consumare argomenti.
Print restituisce void, richiede formato letterale e verifica numero e tipi degli argomenti.

## Funzionamento previsto
L'output segue la stringa di formato e i valori forniti alla chiamata.
La presenza di \n controlla esplicitamente la separazione delle righe.
La proposta è collocare print nella libreria di input/output, non come parola chiave.
Il controllo statico dei formati letterali è approvato e implementato.

## Requisiti di verifica
- Testo senza \n: nessuna nuova riga aggiunta.
- Testo con un \n: una nuova riga nella posizione indicata.
- Chiamate consecutive senza \n: nessun separatore di riga introdotto automaticamente.
I casi sono verificati dalla suite runtime e dai programmi in examples/runtime.

## Confini
%u e formati dinamici non sono introdotti; %% è approvato nella decisione 023.
Escape ammessi: \n, \" e \\; altri escape producono E0301.
Il runtime raccoglie output con limite e lo invia al canale prima di leggere input.
Stringhe e getline: [regole approvate](variables/strings_and_input.md).
L'output di piattaforma e la disponibilità senza OS richiedono decisioni dedicate.

## Motivazione
- [Decisione 005](../decisions/005_nuova_riga_esplicita.md).
