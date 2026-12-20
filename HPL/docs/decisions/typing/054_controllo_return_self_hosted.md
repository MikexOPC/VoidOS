# 054 - Controllo dei return self-hosted

## Scopo
Trasferire in HPL il controllo del contratto dei return espliciti già definito.
Serve a chi usa check/build self-hosted, prima dell'invocazione del backend.

## Confronto
- Rust sposta il risultato nell'uscita della funzione e tratta return come divergente.
  Consente anche l'espressione finale implicita. Costo: distinguere valore e flusso.
- Go controlla l'assegnabilità ai risultati dichiarati e consente risultati nominati.
  Costo: forme differenti di return e regole per i nomi oscurati negli scope interni.
- Zig usa il tipo atteso della funzione e noreturn per le uscite divergenti.
  Costo: risoluzione dei tipi tra valori e percorsi che non proseguono.
Questi costi derivano dalle regole documentate; rimpianti storici non verificati.

## Decisione
Applicare la sintassi esistente con return esplicito, senza aggiungere altre forme.
E0209 per valore presente in void, E0210 per valore assente in funzione con risultato.
Riutilizzare E0215 e la compatibilità identificabile della decisione 053 per i tipi.
Sopprimere il mismatch quando l'espressione ha già prodotto errori.
Conservare il contesto della funzione anche nei blocchi annidati.
Controllo dei percorsi mancanti e dei rami eliminati rimandato a interventi dedicati.
Restano i limiti numerici e delle posizioni originali degli import già documentati.
Per il risultato float, applicare fptrunc alla rappresentazione double già accettata.

## Conseguenze
Costo costante per return, diagnostica lineare sulla riga evidenziata.
Nessuna nuova dipendenza o sintassi; il controllo sarà riusabile nell'analisi completa.
Test su check/build negativi e su esecuzione dei risultati validi.

## Fonti
- https://doc.rust-lang.org/reference/expressions/return-expr.html
- https://doc.rust-lang.org/reference/type-coercions.html
- https://go.dev/ref/spec#Return_statements
- https://ziglang.org/documentation/master/#noreturn
