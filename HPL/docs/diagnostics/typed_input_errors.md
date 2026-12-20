# Diagnostica dell'input con destinazione

## Scopo
Definire errori per getline(&let nome), decisione 029 approvata.

## Funzionamento
| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0115 | L'accesso modificabile richiede &let seguito da una variabile. | Usa &let nome come destinazione di getline. |
| E0221 | getline richiede una destinazione modificabile. | Usa getline(&let nome) oppure getline() per ottenere una stringa. |
| E0222 | Il tipo della destinazione non è supportato da getline. | Usa una variabile string oppure di un tipo intero. |
| E0223 | Il riferimento è consentito soltanto come destinazione di getline o dove il parametro è un riferimento. | Passa un valore alle altre funzioni e usa & o &let soltanto con getline e con parametri riferimento. |

E0115: getline(&let 10), getline(&let); intervallo sul token mancante o invalido. getline(&numero) è ora E0221.
E0221: getline(numero); intervallo sull'argomento.
E0222: bool attivo = true; getline(&let attivo); intervallo sull'accesso.
E0223: print("%d", &let numero); leggi(&numero) con parametro per valore; intervallo sull'accesso.
E0204/E0206 continuano a indicare nome assente o destinazione const.
E0214 segnala più di una destinazione; E0218 segnala il risultato void usato come valore.
E0601/E0602 e gli errori I/O conservano i significati già approvati.

## Confini
Check non legge input; i codici runtime indicano l'intera chiamata getline coinvolta.
L'errore non ripristina l'input già consumato e non rende recuperabile l'esecuzione.
