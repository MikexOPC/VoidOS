# Termini della memoria

## Scopo
Distinguere il comportamento attuale dalle future regole sulle risorse possedute.

## Termini
- Proprietario: valore o binding responsabile della durata di una risorsa posseduta.
- Risorsa posseduta: risorsa con responsabilita di rilascio esclusiva; nessun nuovo tipo ora.
- Copia per valore: nuovo valore utilizzabile senza invalidare quello sorgente.
- Valore condiviso immutabile: valore le cui copie possono condividere byte non modificabili.
- Spostamento o move: trasferimento che rende indisponibile la precedente posizione proprietaria.
- Prestito condiviso: accesso in lettura che non trasferisce la proprieta.
- Prestito esclusivo: accesso modificabile incompatibile con altri accessi sovrapposti alla risorsa.
- Durata del prestito: insieme dei punti in cui l'accesso deve rimanere valido.
- Controllo dei prestiti: analisi statica che rifiuta accessi incompatibili o non validi.
- Stato di inizializzazione: disponibilita del valore lungo i percorsi del programma.
- Rilascio: fine della responsabilita su una risorsa e recupero previsto dal suo contratto.

## Funzionamento e confini
La presenza di un termine non introduce costrutti HPL, un trait Copy o un'istruzione move.
Una copia di string non promette una copia fisica dei byte ne costo costante per ogni futuro tipo.
- Buffer: sequenza di byte posseduta, a lunghezza fissa, proposta nella prima fase di tipi posseduti.
- Riferimento di chiamata: accesso `&x` (condiviso) o `&let x` (esclusivo) valido solo per la durata di una chiamata.
