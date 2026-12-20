# Sicurezza del primo esecutore

## Scopo
Documentare i confini verificati durante la prima esecuzione end-to-end.

## Funzionamento
Analisi statica e verifica del sottoinsieme eseguibile precedono ogni effetto del programma.
Stack espliciti, aritmetica controllata e contatori limitano risorse e profondità delle chiamate.
Non sono esposte API del programma per file, rete o processi; print/getline sono I/O esplicito.

## Confini
Le quote riguardano risorse logiche, non una sandbox di processo o il consumo esatto dell'allocatore.
Copertura strumentata, cargo-fuzz, picco di memoria e timeout di parete non verificati.
Non è dimostrata sicurezza universale per qualunque input.

## Dettagli
- [Limiti del runtime](runtime_limits.md).
- [Caricamento dei moduli e rischio residuo del filesystem](modules/overview.md).
