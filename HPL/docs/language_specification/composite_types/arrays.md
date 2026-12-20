# Array a lunghezza fissa

## Stato
Specifica approvata il 2026-12-16, decisione [045](../../decisions/composite_types/045_array_lunghezza_fissa.md).

## Cosa fanno
Un array a lunghezza fissa raccoglie `N` valori dello stesso tipo, indicizzati da `0` a `N - 1`.

## Come funzionano
Grammatica (integrata in `grammar.ebnf`):
- Dichiarazione: `int dati[4] = [1, 2, 3, 4];`, `int zeri[10] = [0; 10];`, `int byte_arr[4]: u8 = [u8(0); 4];`.
- Parametri e campi: `int dati[4]`, `&int dati[4]`, `&let int dati[4]`; dentro struct `int valori[4];`.
- Ritorno di funzione: `function crea(): int[4]` oppure `u8[4]`, `Punto[2]`.
- Accesso e modifica: `dati[i]`, `let dati[i] = 100;`, `riga.valori[i]`, `let punti[i].x = 5;`.

Regole:
- AR1: la lunghezza `N` è un letterale intero nel tipo (`1 <= N <= 1024`); `int a[4]` e `int b[5]` sono tipi diversi.
- AR2: tutti gli elementi sono inizializzati alla creazione con lista completa `[e0, e1, ...]` o ripetizione `[valore; N]`.
  Nella forma `[valore; N]`, l'espressione `valore` viene valutata una sola volta e copiata `N` volte.
- AR3: nella prima fase gli elementi sono solo tipi copiabili (`bool`, interi, `string`, struct copiabili).
  Niente `buffer`, struct non copiabili né array di array.
- AR4: un array è un valore copiabile: assegnazione, passaggio per valore e ritorno copiano gli elementi.
- AR5: indice `dati[i]` richiede tipo `int` (`i32`). A runtime un indice `< 0` o `>= N` produce errore `E1206`.
- AR6: scrittura `let dati[i] = x;` consentita solo se `dati` è modificabile (non `const` e non `&dati`; ammessa su `&let dati`).
- AR7: prestiti `&dati` e `&let dati` (e `&riga.valori` / `&let riga.valori`) validi per la chiamata; vietato `&dati[i]` nella prima fase.
- AR8: `==`, `!=` e gli altri operatori tra array non esistono; un array può essere globale (tutti copiabili).
- AR9: quota runtime `maximum_array_elements` (default `65536` elementi vivi); il superamento produce `E1207`.
- AR10: layout in memoria e ABI non sono specificati.

## Errori
- Parser: `E0118` (`]` mancante), `E0119` (lunghezza non valida nella dichiarazione o ripetizione).
- Semantica: `E1201` (lunghezza `< 1` o `> 1024`), `E1202` (tipo elemento non copiabile o array annidato),
  `E1203` (numero elementi diverso dalla lunghezza), `E1204` (indicizzazione su non-array), `E1205` (indice non `int`).
- Runtime: `E1206` (indice fuori limite), `E1207` (quota elementi array superata).
- Riusati: `E0206` (`const` o `&dati`), `E0215` (tipi), `E0216` (operatori), `E1002`/`E1004`/`E1009` (prestiti), `E0402` (`run` AST).

## Esempi non validi
```hpl
int a[0] = [0; 0];                  // E1201: lunghezza minima 1
int b[3] = [1, 2];                  // E1203: numero elementi diverso da 3
int c[2] = [10, 20];
int v = c[2];                       // E1206 a runtime: indice fuori limite
```

## Cosa non fanno
Niente array dinamici, slice, array 2D, array di `buffer`, lunghezza `0`, inizializzazione parziale né modifica multipla su una riga.
