# Il tipo buffer

## Cosa fa
Sequenza di byte posseduta, di lunghezza fissa decisa alla creazione. Ogni byte è un `u8`.
Serve a chi scrive librerie e sistemi: memoria utilizzabile senza GC e con accessi controllati.

## Come funziona
- Dichiarazione: `buffer dati = buffer_new(dimensione);` con dimensione di tipo int (i32); anche gli indici sono int.
- Contenuto iniziale: tutti i byte a zero. Non esiste memoria non inizializzata.
- `buffer_len(&dati): int` lunghezza in byte.
- `buffer_get(&dati, indice): u8` legge; `buffer_set(&let dati, indice, valore)` scrive un `u8`.
- `buffer_copy(&dati): buffer` crea un nuovo buffer uguale: l'unica copia, sempre esplicita.
- Assegnare o passare un buffer per valore lo sposta ([regole](moves_and_drops.md)); `const buffer` non si può
  modificare né prestare in modo esclusivo.
- Il rilascio libera i byte e restituisce la quota: fine scope, fine funzione, Discard o nuova assegnazione dopo l'allocazione del nuovo valore.
- Un buffer non può essere variabile globale nella prima fase: evita accessi nascosti mentre è prestato.
- I nomi `buffer_new`, `buffer_len`, `buffer_get`, `buffer_set` e `buffer_copy` sono riservati come `print`.

## Errori attesi (codici provvisori, fissati all'implementazione)
- E1006: indice negativo o oltre la lunghezza, a runtime; evidenzia la chiamata (messaggio fisso, senza i numeri).
- E1007: dimensione negativa, o byte vivi oltre `maximum_buffer_bytes` (RuntimeLimits, default 1 MiB), a runtime.
La copia con buffer_copy alloca prima del rilascio di qualsiasi valore: la quota deve bastare per entrambi.
- E1005: buffer dichiarato come variabile globale.
Il limite conta i byte dei buffer vivi, come il testo vivo; il rilascio libera la quota.

## Esempio (eseguibile con run-ir)
```hpl
int main() {
    buffer dati = buffer_new(4);
    buffer_set(&let dati, 0, u8(7));
    print("%d %d\n", i32(buffer_get(&dati, 0)), buffer_len(&dati));
}
```
Output atteso: `7 4` e nuova riga.

## Cosa non fa
Niente ridimensionamento, slice, vista su stringhe, accesso fuori dai limiti né allocatori scelti dall'utente.
