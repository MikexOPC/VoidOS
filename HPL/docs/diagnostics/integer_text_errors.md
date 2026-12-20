# Errori del testo numerico

## Scopo e funzionamento
Distinguere testo malformato, valore non rappresentabile e nomi delle API ridefiniti.
E0601/E0602 evidenziano la chiamata completa; E0220 la definizione della funzione.

| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0601 | Il testo non rappresenta un intero decimale valido. | Usa un segno facoltativo seguito da cifre ASCII, senza spazi o separatori. |
| E0602 | L'intero letto dal testo supera l'intervallo del tipo richiesto. | Riduci il valore oppure usa parse_i64 per ottenere un intero più ampio. |
| E0220 | Il nome della funzione è riservato alla lettura di interi da testo. | Scegli un nome diverso da parse_int e da parse_ seguito da un tipo intero per la funzione. |

## Esempi
`parse_int("abc")` produce E0601 quando eseguito.
`parse_int("3000000000")` produce E0602 quando eseguito.
`parse_i64("999999999999999999999x")` produce E0601: il formato ha precedenza.
`function parse_int(string testo): int { return 1; }` produce E0220 durante check.
Arità errata usa E0214; tipo errato usa E0215; void come valore usa E0218.

## Confini
Il compilatore non esegue il parsing nemmeno per argomenti letterali.
La lettura della riga continua a usare E0501-E0505 e le quote di testo E0407.
L'overflow nel successivo calcolo resta E0403, distinto dall'intervallo del testo letto.
