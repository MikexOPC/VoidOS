# Spostamenti e rilasci

## Cosa fanno
Fissano quando un valore posseduto cambia proprietario e quando la sua memoria viene liberata.

## Come funzionano
- M1: usare una variabile `buffer` per valore (inizializzare, assegnare con `let`, passare, restituire) la sposta.
- M2: dopo lo spostamento la variabile è indisponibile su quel percorso; usarla è E1001.
- M3: un `let` sulla variabile spostata la ricostruisce: torna disponibile. Il vecchio valore, se presente, si rilascia.
- M4: se una variabile è spostata solo su alcuni percorsi (ramo, ciclo), è indisponibile dopo l'unione.
- M5: la copia è solo `buffer_copy(&x)`; nessuna copia implicita, nessun tipo copiabile oltre agli scalari e a string.
- D1: rilascio a fine scope, in ordine inverso di dichiarazione, per le variabili ancora disponibili.
- D2: un `return` rilascia le variabili locali dopo aver spostato il risultato; break e continue rilasciano quelle
  degli scope abbandonati; i temporanei non usati si rilasciano a fine istruzione.
- D3: rilascio senza codice dell'utente: libera i byte e restituisce la quota; non è osservabile altrimenti.
- D4: un errore di runtime termina il programma; il rilascio dei valori vivi non produce altri errori.
- D5: l'ordine di valutazione degli argomenti resta da sinistra a destra; lo spostamento avviene alla chiamata.

## Controllo
Spostamenti e prestiti si verificano sul grafo del flusso: l'analisi di disponibilità distingue un binding spostato
(E1001) da uno non dichiarato (E0907). `check` costruisce IR e grafo dopo l'analisi dell'AST (fase 4).
Il rilascio è implicito: la fine di uno scope, di una funzione o un passo Discard liberano i valori vivi; il grafo non ha
passi di rilascio espliciti perché il rilascio non ha effetti osservabili oltre alla quota (D3).

## Errore atteso
- E1001: uso di un valore spostato. Il messaggio indica dove è stato spostato e propone `buffer_copy(&x)`.

## Esempio non valido (non ancora eseguibile)
```hpl
int main() {
    buffer a = buffer_new(2);
    buffer b = a;
    print("%d\n", buffer_len(&a));
}
```
Atteso: E1001 su `a` nella chiamata a `buffer_len`.

## Cosa non fanno
Niente distruttori dell'utente, rilascio anticipato all'ultimo uso né garanzie sull'ordine tra temporanei diversi.
