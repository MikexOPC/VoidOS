# 053 - Controllo delle assegnazioni self-hosted

## Contesto
Check self-hosted emette store LLVM senza confrontare i tipi sorgente.
Serve agli utenti di hplc_self per rifiutare assegnazioni incompatibili prima del backend.
Si applicano VARIABLE-001 e CONVERSION-001 della specifica esistente.

## Confronto
- Rust limita le coercizioni a siti determinati e propaga il tipo atteso.
  Vantaggio: controllo locale. Costo: regole di propagazione anche nei compositi.
  La specificazione delle coercizioni tra rami presenta complessità ancora documentate.
- Go distingue assegnabilità, identità dei tipi e costanti rappresentabili.
  Vantaggio: letterali contestuali. Costo: trattare separatamente costanti e valori tipizzati.
- Zig consente coercizioni sicure e non ambigue, con cast espliciti negli altri casi.
  Vantaggio: conserva l'informazione. Costo: verifica di intervalli e contesto dei risultati.
Problemi e costi sopra sono dedotti dalle regole documentate.
Rimpianti storici specifici di Go e Zig non verificati nelle fonti consultate.

## Decisione
Confrontare i tipi HPL prima degli store locali, comprese destinazioni campo/indice.
Controllare anche ogni elemento dei letterali array nelle dichiarazioni.
Riutilizzare E0215 con tipi atteso/ottenuto e posizione iniziale del valore.
Sopprimere il mismatch quando l'espressione ha già prodotto un errore.
Il tipo del costruttore list_new è contestuale, distinto internamente dalle liste tipizzate.
Restano le rappresentazioni numeriche preesistenti di ExprRes.
Gli interi di ampiezza ridotta sono ancora rappresentati come int in diverse builtin.
Questo passo rifiuta incompatibilità tra categorie e tipi compositi identificabili.
La parità numerica completa richiede conservare tipo e origine dei letterali in ExprRes.
Globali, return e argomenti appartengono a interventi successivi.

## Conseguenze
Costo: controllo costante per assegnazione e confronto dei nomi dei tipi.
Nessuna nuova sintassi o conversione del linguaggio.
Il controllo è sostituibile quando arriverà l'analisi semantica completa.
Le funzioni monolitiche e i file esistenti oltre i limiti della checklist restano da dividere.

## Fonti
- https://doc.rust-lang.org/reference/type-coercions.html
- https://go.dev/ref/spec#Assignability
- https://ziglang.org/documentation/master/#Type-Coercion
