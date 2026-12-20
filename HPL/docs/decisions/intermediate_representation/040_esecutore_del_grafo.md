# 040: esecutore del grafo del flusso

## Stato e problema
2026-10-30: tappa 3 del piano 038. Serve un esecutore del grafo per confrontare AST, IR e grafo prima di
sostituire run-ir. Non cambia la semantica di HPL e non aggiunge comandi: solo API Rust.

## Confronto (non verificato: da memoria, senza accesso al web in questo intervento)
- Miri (interprete della MIR di Rust): esegue blocchi e terminatori con un frame per funzione e locali
  espliciti; ha un controllo di risorse limitato. Costo: velocità bassa, ma semantica fedele.
- Lua 5.4 (macchina a registri): conta le istruzioni con un hook; il costo di una istruzione è uniforme.
  Rimpianto noto: il conteggio dipende dal bytecode, quindi cambia fra versioni.
- Interpreti WebAssembly con "fuel" (ad esempio wasmi): ogni istruzione costa una quantità prefissata,
  anche diversa fra istruzioni; il carburante misura lavoro logico, non tempo.
Sono ricordi da verificare sulle fonti ufficiali prima di citarli come riferimento.

## Scelta
- Un frame per funzione con temporanei come slot `Option<Value>`; un frame iniziale per i globali.
- Un temporaneo si sposta quando viene letto (take): la vita dei valori coincide con la pila dei valori
  dell'IR, quindi la quota del testo vivo si comporta in modo uguale. Per questo l'IR a blocchi ha il passo
  Discard per le espressioni usate come istruzione.
- Getline con destinazione è il passo ReadIntoBinding, limitato a un binding: non è un riferimento generale.
- Le chiamate portano l'ID dell'espressione di origine per ritrovare il piano di formato di print.
- Quota delle azioni: ogni passo e ogni terminatore costa 1. NON coincide con i task dell'IR: il grafo ne
  usa meno. Le quote maximum_tasks e maximum_values non si applicano. Le altre quote sono preservate.
- Nessuna dipendenza nuova; preflight di run-ir riusato rendendo visibile al modulo runtime il solo preflight.

## Conseguenze
- Le soglie di maximum_steps divergono da AST e IR; vedi runtime/flow_execution/overview.md per i pesi
  che le renderebbero uguali. Va deciso prima di sostituire run-ir.
- Duplicazione temporanea di bindings, aritmetica e conversioni rispetto a run-ir: da eliminare al cambio.
- Costo misurato: pari a run-ir nei cicli, circa +28% nella ricorsione (benchmarks/results).

## Fonti
Nessuna consultata online in questo intervento; vedi sopra.
