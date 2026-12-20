# Assegnazioni incompatibili nel compilatore self-hosted

## Causa
Il percorso locale emetteva store LLVM usando il tipo della destinazione senza
confrontarlo con il tipo HPL del valore. Check poteva accettare stringhe in interi.

## Correzione
Un passaggio preliminare verifica anche i rami if eliminati, prima della build ottimizzata.
Chiamate ordinarie e condizioni vengono confrontate con firme e tipo bool prima del backend.
Le inizializzazioni e assegnazioni locali confrontano i tipi identificabili.
E0215 incrementa il contatore di errori, bloccando la successiva compilazione nativa.
Le assegnazioni indicizzate e ai campi usano il tipo risolto della destinazione.
Anche i return espliciti controllano presenza e tipo del valore prima del backend.
E0209 ed E0210 rifiutano i return di forma incompatibile con la firma.
La diagnostica avanza linearmente sulla riga, senza costruire stringhe quadratiche.

## Verifiche e confini
La suite scripts/self_host/test_assignment_types.ps1 verifica check e build negativi.
Verifica anche output di un programma valido e soppressione degli errori derivati.
La parità numerica e il percorso delle globali richiedono ancora lavoro.
Fuzzing, copertura strumentata e sicurezza generale del compilatore restano aperti.
Test dei return in scripts/self_host/test_return_types.ps1 su check, build ed esecuzione.
Restano aperti i percorsi senza return; gli if costanti sono verificati secondo la 057.
