# 055 - Firme e condizioni self-hosted

## Scopo
Applicare CALL-004/005 e CONTROL-003 nel compilatore HPL.
Serve alla parità dei comandi check/build con Stage 0, senza nuova sintassi.

## Confronto
- Rust risolve il chiamabile e controlla gli argomenti; le condizioni richiedono bool.
  Trait e prestiti rendono più complessa la risoluzione dei callable.
- Go controlla assegnabilità e arità; distingue anche funzioni variadiche.
  Le eccezioni per le chiamate variadiche aggiungono regole dedicate.
- Zig verifica i parametri e supporta inferenza anytype e parametri comptime.
  L'analisi dipendente dal contesto è più complessa di una firma fissa.
Costi dedotti dalle regole documentate; rimpianti storici non verificati.

## Decisione
Usare firme fisse delle funzioni ordinarie già raccolte prima dell'emissione.
Conservare posizione dei parametri e numero nella firma interna.
Leggere progressivamente i tipi dei parametri durante la chiamata.
Controllare E0213 per nome assente, E0214 per arità ed E0215 per tipi identificabili.
Riutilizzare i limiti numerici della 053, senza conversioni nuove.
Riconoscere int/i32 nei prestiti e abbassare con fptrunc gli argomenti float contestuali.
I prestiti mantengono il prefisso ref interno; mutabilità del prestito ancora da verificare.
Per if/while/for richiedere bool con E0207 prima di usare il risultato come condizione.
Builtin, costruttori e rami eliminati prima dell'analisi richiedono verifiche dedicate.

## Costi e reversibilità
Lookup funzione lineare come il percorso precedente; lettura parametri lineare nella firma.
Il numero di funzioni può moltiplicare il costo totale delle chiamate.
Una tabella indicizzata richiederà benchmark dedicati prima della sostituzione.
Strutture interne modificabili senza cambiare sintassi o file pubblici.

## Fonti
- https://doc.rust-lang.org/reference/expressions/call-expr.html
- https://go.dev/ref/spec#Calls
- https://ziglang.org/documentation/master/#Functions
