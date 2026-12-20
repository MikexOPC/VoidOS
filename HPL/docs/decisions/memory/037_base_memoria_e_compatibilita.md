# 037: base della memoria e compatibilita delle stringhe

## Stato e contesto
2026-10-16: adottata come precisazione della 036; nessuna nuova sintassi o gestione nativa.
L'utente conferma che le stringhe conservano assegnazione/passaggio per valore attuali.
Problema: evitare di confondere una direzione sull'ownership con garanzie gia implementate.
Beneficiari: chi scrive HPL ora e chi aggiungera tipi posseduti al compilatore.

## Confronto con fonti primarie verificate
- Rust: controlli statici di proprieta e prestito; MIR rende espliciti copy, move e posizioni.
  Permette controlli dipendenti dai percorsi, al costo di un'analisi e diagnostiche complesse.
  RFC 2094 documenta i programmi ostacolati dalle vecchie durate lessicali e la soluzione NLL.
- Go: GC gestisce il recupero; la guida espone il compromesso fra CPU, memoria e frequenza.
  Semplifica la responsabilita del chiamante; richiede supporto a runtime e risorse proprie.
- Swift: ARC mantiene conti dei riferimenti per le istanze di classe; i cicli forti possono
  trattenere memoria e richiedono relazioni weak/unowned o altre modifiche alla struttura.
  Questo non rende un riferimento condiviso equivalente a un proprietario esclusivo.
- Zig 0.15.2: allocatori espliciti e durata dei puntatori a carico del programmatore.
  Lascia controllo sulle risorse; i controlli di runtime non sono un controllo statico dei prestiti.
Non si attribuiscono rimpianti agli autori: sono riportati vincoli documentati e costi progettuali.

## Decisione
Conservare scalari copiabili e stringhe immutabili condivise secondo la specifica attuale.
Il conteggio dei riferimenti delle stringhe e una scelta del runtime attuale, non un borrow checker.
Mantenere la direzione proprietario unico/prestiti per futuri tipi che possiedono risorse.
Prima introdurre CFG e analisi interne; poi un tipo posseduto e i suoi controlli insieme.
Questo ordine sostituisce la sequenza ambigua della 036: niente puntatori/array pubblici
con la promessa di aggiungere il controllo di sicurezza in una fase successiva.
La CFG e la scelta tecnica del progetto per analizzare percorsi, non un requisito universale.
Nessun GC obbligatorio generalizzato e nessun nuovo comportamento di unsafe.

## Costi e reversibilita
Nessun costo runtime aggiunto da questa decisione; non cambia gli esecutori attuali.
La fase futura costa rappresentazione dei flussi, analisi, diagnostiche e suite di conformita.
Cambiare le stringhe in move-only romperebbe programmi: richiederebbe un'altra decisione
e accordo esplicito; non discende automaticamente dall'introduzione dell'ownership.
Il piano tecnico si puo rivedere; sintassi e regole di nuovi tipi restano da approvare.
Contratto attuale: ../../language_specification/memory/ownership_foundation.md.

## Fonti consultate il 2026-10-16
- https://doc.rust-lang.org/book/ch04-01-what-is-ownership.html
- https://doc.rust-lang.org/book/ch04-02-references-and-borrowing.html
- https://rustc-dev-guide.rust-lang.org/mir/index.html
- https://rust-lang.github.io/rfcs/2094-nll.html
- https://go.dev/doc/gc-guide
- https://github.com/swiftlang/swift-book/blob/main/TSPL.docc/LanguageGuide/AutomaticReferenceCounting.md
- https://ziglang.org/documentation/0.15.2/#Lifetime-and-Ownership
