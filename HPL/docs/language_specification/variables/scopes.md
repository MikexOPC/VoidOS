# Scope delle variabili

## Scopo e regole approvate
SCOPE-001: binding locale visibile dopo la dichiarazione fino alla fine del blocco.
SCOPE-002: duplicare un nome nello stesso scope produce errore.
SCOPE-003: un blocco interno può dichiarare un binding distinto con lo stesso nome.
SCOPE-004: parametri visibili nel corpo della funzione, nello stesso scope del blocco principale.
SCOPE-005: le funzioni vedono i globali del sorgente; non vedono locali di altre funzioni.
SCOPE-006: la variabile dichiarata nel for non esiste fuori dal ciclo.

## Funzionamento
Gli inizializzatori sono controllati prima di introdurre il nuovo binding.
Gli inizializzatori globali vedono i globali precedenti; le funzioni vedono la tabella completa.
La risoluzione sceglie il binding più interno attivo.
Const impedisce sia let sia ++ sul binding risolto.

## Verifica e confini
Test su duplicati, shadowing, uscita dai blocchi, parametri, globali, for e const.
I controlli non eseguono programmi e non verificano ancora tipi o funzioni chiamate.
Gli errori sulle modifiche evidenziano l'intervallo dell'istruzione coinvolta.
