# Errori della rappresentazione intermedia

## Scopo
Definire i fallimenti della fase dopo l'analisi semantica.

## Funzionamento
| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0701 | Il costrutto non è supportato dalla prima rappresentazione intermedia. | Usa bool, tipi interi, string e le chiamate supportate dal nucleo HPL. |
| E0702 | Limite del numero di nodi della rappresentazione intermedia superato. | Riduci il programma o aumenta il limite dei nodi intermedi. |

E0701: int main() { float numero = 1; }, intervallo della dichiarazione.
E0702: programma non vuoto con LoweringLimits.maximum_nodes = 0.
Gli span indicano il costrutto da abbassare; il dump non viene emesso in caso di errore.
Gli errori lessicali, sintattici e semantici conservano codici e ordine precedenti.

## Confini
Non sono errori runtime: ir non esegue il programma, anche con input o divisioni per zero.
Il superamento del limite interrompe la generazione, senza programma intermedio parziale.
