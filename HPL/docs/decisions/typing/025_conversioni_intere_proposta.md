# 025: conversioni intere approvate

## Contesto
La decisione 008 approva tipo(valore) e controlli di intervallo.
Assignment_and_conversion lascia esplicitamente aperte le conversioni fra interi.
Problema: usare nello stesso programma i16 e i64 senza conversioni implicite.
Beneficiari: autori di funzioni con argomenti e risultati di ampiezze diverse.
Regole approvate dall'utente il 2026-10-15, prima dell'implementazione.

## Confronto verificato il 2026-10-15
Rust as conserva il valore allargando; restringendo tronca i bit.
La conversione è esplicita ma può perdere informazione; TryFrom offre una variante fallibile.
Go usa tipo(valore): conversioni intere non costanti troncano all'ampiezza di destinazione.
L'operazione non segnala overflow; le costanti hanno regole separate di rappresentabilità.
Questo facilita operazioni sui bit ma può nascondere un valore applicativo fuori intervallo.
Zig intCast conserva il valore e richiede che sia rappresentabile nel tipo di destinazione.
Fuori intervallo è illegal behavior rilevato nelle modalità con runtime safety.
Il comportamento dipende dalle garanzie della modalità di compilazione.
Per HPL proponiamo un errore definito in ogni modalità; nessuna perdita silenziosa di bit.
Conseguenze sopra valutate per HPL; le fonti non documentano rimpianti degli autori.

## Regole approvate
int(valore) e i16(valore) producono i16.
i64(valore) produce i64.
Esattamente un argomento i16 o i64; bool, string, void e altri tipi non sono convertibili qui.
La variabile originale mantiene tipo e valore; conversione verso lo stesso tipo ammessa.
Il valore viene calcolato una sola volta, poi controllato nel tipo di destinazione.
Valore fuori intervallo a runtime: errore E0403, senza saturazione o troncamento dei bit.
L'espressione argomento conserva il tipo intero inferibile da variabili, operatori e funzioni.
Se non ha un tipo intero inferibile, i letterali ricevono il tipo della conversione.
Esempio: i64(40000) valido; int(40000) rifiutato staticamente con E0217.
Esempio: i64(numero_i16 + 1) calcola prima la somma in i16, poi converte in i64.
Check verifica tipi e intervalli dei letterali; non valuta conversioni o aritmetica costante.
Quindi int(i64(40000)) passa check ma produce E0403 quando eseguito.
I nomi int/i16/i64 identificano le conversioni; ridefinizioni come funzioni non supportate.

## Costi e confini
Controlli di arità/tipo, contesto dei letterali, conversione runtime e test dei limiti.
Nessuna dipendenza, nuova produzione grammaticale, parola chiave o fase del compilatore.
Un programma dimostrativo allargherà un i16 e restringerà un i64 rappresentabile.
Rimozione o modifica dopo la stabilità richiederebbe migrazione.
Float/double, testo verso numero e gestione recuperabile degli errori restano separati.
E0219 segnala funzioni che tentano di ridefinire i nomi delle conversioni.

## Fonti ufficiali
- https://doc.rust-lang.org/reference/expressions/operator-expr.html#numeric-cast
- https://doc.rust-lang.org/std/convert/trait.TryFrom.html
- https://go.dev/ref/spec#Conversions_between_numeric_types
- https://ziglang.org/documentation/master/#intCast
