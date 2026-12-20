# 029: input con accesso modificabile, regole approvate

## Contesto e stato
Regole di dettaglio approvate dall'utente il 2026-10-15 prima del codice.
L'utente ha proposto getline(&let numero): & individua la variabile, let autorizza la modifica.
Problema: leggere un numero direttamente in una variabile del tipo richiesto.
Beneficiari: autori di programmi interattivi; il valore aggiornato resta dopo la chiamata.
Questa decisione propone un'estensione della 024 e riusa il parsing rigoroso della 026.
Implementazione: argomento MutableAccess nell'AST, senza valore riferimento nel runtime.

## Confronto verificato
Rust distingue accesso condiviso e &mut esclusivo, controllando validità e durata.
Questo permette modifiche senza trasferire la proprietà; impone vincoli sulle sovrapposizioni.
Il libro documenta la difficoltà iniziale di questi vincoli per chi apprende Rust.
Go fmt.Scanln riceve puntatori e scrive gli elementi letti, restituendo conteggio ed errore.
Facilita l'input tipizzato; con più destinazioni può riuscire solo una parte della scansione.
Inoltre segue regole di separazione in elementi, diverse dalla lettura di una riga intera.
Zig espone puntatori tipizzati e accesso esplicito alla memoria, utile anche nei sistemi.
La validità della memoria durante l'accesso è responsabilità del programmatore.
Questa libertà richiederebbe garanzie ulteriori per gli obiettivi di sicurezza di HPL.
Non risultano rimpianti degli autori nelle fonti consultate; non vengono attribuiti.

## Scelta approvata e motivo
Un solo accesso modificabile, limitato alla chiamata predefinita getline.
Destinazione: nome di variabile inizializzata e modificabile, string oppure i16/i64.
Getline con destinazione restituisce void; getline() continua a restituire string.
Lettura completa, validazione e controllo delle quote precedono l'unica assegnazione.
L'input numerico usa esattamente le regole e gli errori di parse_int/parse_i64.
Nessun puntatore memorizzabile, indirizzo numerico o accesso a memoria liberata.
L'accesso esclusivo termina al ritorno; getline non esegue funzioni HPL durante la lettura.
Nessun accesso concorrente al sorgente della variabile nel modello sequenziale attuale.
Non si tratta ancora del sistema generale di riferimenti, ownership o concorrenza.

## Complessità, alternative e reversibilità
Costo: token &, argomento dedicato nell'AST, controlli di destinazione e scrittura nel runtime.
Il formato &let non è una normale espressione e non richiede un tipo riferimento pubblico.
Alternativa minima: conservare solo let numero = parse_int(getline()), già disponibile.
Alternativa generale: riferimenti in tutte le funzioni, con maggior costo di specifica e analisi.
Due forme di getline sono intenzionali: ottenere un valore o aggiornare una destinazione.
Nessun overload viene introdotto per le funzioni ordinarie.
La proposta si può cambiare prima del codice; dopo l'adozione la rimozione rompe sorgenti.
Nessuna nuova dipendenza; costo di lettura e parsing lineare nella lunghezza della riga.

## Fonti primarie
- [Rust: references and borrowing](https://doc.rust-lang.org/book/ch04-02-references-and-borrowing.html).
- [Go: fmt, scanning e Scanln](https://go.dev/pkg/fmt/?m=old#Scanln).
- [Zig 0.15.2: pointers](https://ziglang.org/documentation/0.15.2/#Pointers).
- [Zig: lifetime and ownership](https://ziglang.org/documentation/0.15.2/#Lifetime-and-Ownership).

## Confini
Specifica approvata: ../../language_specification/standard_library/typed_input_proposal.md.
Test e benchmark: ../../runtime/input_output/typed_input_verification.md.
