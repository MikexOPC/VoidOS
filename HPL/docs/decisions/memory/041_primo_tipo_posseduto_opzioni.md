# 041: primo tipo posseduto, opzioni (proposta)

## Stato e contesto
2026-10-30: livello C scelto dall'utente (diversa dalla raccomandazione B); scelte complete nella [042](042_ownership_livello_c_prima_fase.md).
Nessun codice, sintassi o tipo introdotto: serve la specifica, da concordare prima del codice.
La [036](036_ownership_e_borrowing.md) fissa la direzione: proprietario unico, spostamento per default, prestiti
verificati staticamente. La [037](037_base_memoria_e_compatibilita.md) vuole tipo e controlli insieme.
Il grafo ha già: disponibilità dei binding (E0907), letture uniche (E0909) e ultimi usi (038, tappa 4).
Mancano: quale tipo, che forma hanno i prestiti, quando si rilascia.

## Problema, beneficiari, costo, reversibilità
Risolve: gestire risorse e memoria senza GC e senza comportamento indefinito. Serve a chi scrive HPL di sistema
(obiettivo OS, driver, librerie). Costo: nuove regole nel linguaggio e nelle diagnostiche. Rimovibile solo finché
nessun programma usa il tipo; dopo serve una nuova decisione e una migrazione.

## Riferimenti studiati
- Rust: riferimenti `&T`/`&mut T` di prima classe con lifetime; NLL riduce i falsi rifiuti ma resta l'analisi più
  costosa da implementare e da spiegare. Fonti nella 037 (libro, MIR, RFC 2094).
- Hylo: niente riferimenti; ogni parametro ha una convenzione (`let` lettura, `inout` mutazione unica, `sink`
  consumo, `set` inizializzazione). Gli accessi non si memorizzano, quindi non servono annotazioni di durata.
  [Tour](https://docs.hylo-lang.org/language-tour/functions-and-methods). Dettagli di `sink`/`set` da fonte secondaria.
- Swift 5.9: tipi non copiabili (SE-0390) e modificatori `borrowing`/`consuming` sui parametri (SE-0377), aggiunti
  senza rompere il codice esistente. [SE-0377](https://github.com/swiftlang/swift-evolution/blob/main/proposals/0377-parameter-ownership-modifiers.md);
  SE-0390 non letto per intero.
- C++ `unique_ptr`: solo movimento, copia vietata, rilascio nel distruttore.
  [cppreference](https://en.cppreference.com/w/cpp/memory/unique_ptr/operator%3D). Il moved-from resta usabile: errore noto.

## Opzioni
- A, solo movimento: un tipo posseduto, passato per valore e restituito; nessun prestito. Controllo: disponibilità e
  ultimi usi, già pronti. Costo basso; ergonomia povera (ogni funzione deve restituire ciò che riceve).
- B, convenzioni di passaggio (stile Hylo/Swift): come A, più parametri `let` (lettura), `inout` (mutazione) e
  `sink` (consumo). Nessun riferimento memorizzabile, nessuna annotazione di durata. Controlli aggiuntivi: unicità
  degli `inout` e nessuna fuga dell'accesso, locali al punto di chiamata. Costo medio; non esprime strutture che
  contengono riferimenti.
- C, riferimenti alla Rust: `&`/`&mut` come valori, lifetime nelle firme, regole di non sovrapposizione sui percorsi.
  Massima espressività; costo alto in analisi, diagnostiche (standard Rust/Elm) e conformità.
- D, conteggio dei riferimenti generale (stile Swift ARC): semplice, ma contraddice il proprietario unico della 036 e
  ha cicli e costo a runtime. Elencata per contrasto; richiede di cambiare la 036.

## Raccomandazione
B, in due fasi: prima il tipo con movimento e parametri `let` e `sink`; poi `inout`. Motivo: realizza la 036 con
un controllo molto più piccolo di C, riusa le analisi già nel grafo e lascia aperta la strada a C se emergono
strutture con riferimenti. Rischio: Hylo è meno diffuso e il suo uso nei sistemi non è provato qui.

## Scelte da fare con l'utente
1. Livello: C (scelto dall'utente il 2026-10-30; raccomandato era B). 2. Primo tipo concreto; proposta: `buffer` di byte a dimensione fissa
con controllo dei limiti. 3. Copia: vietata o solo esplicita. 4. Rilascio: a fine scope (prevedibile, come Rust
e C++) o all'ultimo uso; proposta: fine scope. 5. Sintassi dei parametri: solo dopo la scelta 1.

## Non verificato
Dettagli di Hylo oltre al tour, testo completo di SE-0390; nessun confronto di prestazioni.
