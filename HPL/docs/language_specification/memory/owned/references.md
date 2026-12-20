# Riferimenti di chiamata

## Cosa fanno
Permettono a una funzione di leggere o modificare un valore posseduto senza prenderne la proprietà.
`&x` è un riferimento condiviso (sola lettura); `&let x` è esclusivo (lettura e scrittura).
`&let` unifica la forma già usata da `getline(&let nome)`: quella chiamata resta valida e identica.

## Come funzionano
Sintassi proposta (da integrare in grammar.ebnf insieme al parser):
```
parametro   = [ marcatore ] nome_tipo identificatore ;
argomento   = [ marcatore ] espressione ;
marcatore   = "&" | "&" "let" ;
```
- R1: nell'argomento, il marcatore si applica a un nome di variabile; `&let` richiede una variabile non const.
- R2: un parametro `&buffer dati` o `&let buffer dati` vale solo dentro la funzione, come nome del prestito.
- R3: passare a un'altra chiamata un parametro già riferimento non richiede il marcatore (riprestito).
- R4: un riferimento esiste dalla chiamata al suo ritorno; non si dichiara una variabile di tipo riferimento,
  non si restituisce, non si assegna e non si usa in `let`.
- R5: nella stessa chiamata, un `&let x` è incompatibile con ogni altro uso di `x` (anche `&x` o per valore).
  Più `&x` condivisi sullo stesso `x` sono validi.
- R6: la variabile prestata deve essere disponibile (non spostata) e resta tale dopo la chiamata.
- R7: i riferimenti sono limitati a valori posseduti e a `getline`; scalari e string si passano per valore.

## Errori attesi (codici provvisori)
- E1002: uso di `x` incompatibile con un `&let x` della stessa chiamata (R5).
- E0206 (riuso): `&let` applicato a una variabile const (R1); un non-nome è già E0115.
- E1008: parametro riferimento di tipo non posseduto (R7). E1009: argomento che non corrisponde all'accesso del parametro.
- E1004: tipo riferimento in un risultato, in una variabile o in un assegnamento (R4).

## Esempio non valido (non ancora eseguibile)
```hpl
function copia_in(&let buffer destinazione, &buffer origine) { }
int main() { buffer a = buffer_new(2); copia_in(&let a, &a); }
```
Atteso: E1002 sull'argomento `&a`.

## Cosa non fanno
Niente riferimenti nei campi, nei risultati o nelle variabili locali, e nessuna annotazione di durata: sono rinviati.
