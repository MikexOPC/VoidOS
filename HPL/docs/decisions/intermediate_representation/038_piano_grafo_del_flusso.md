# 038: piano della IR a grafo del flusso

## Stato e problema
2026-10-16: piano tecnico interno, senza nuova API o comando promessi.
2026-10-30: tappe 1-4 implementate (modello, verificatore, esecutore, analisi dei binding); tipo posseduto ancora da decidere con l'utente.
Prepara la 037, senza sostituire la semantica delle decisioni 030/031.
Servono posizioni esplicite di lettura, scrittura, chiamata e uscita per analizzare i percorsi.
Un grafo che lascia nascosti chiamate o cortocircuiti negli alberi non basta a questo piano.

## Confronto verificato
- Rust MIR: posizioni, copy/move, basic block e terminatori; usa una rappresentazione
  semplificata per controlli di sicurezza dipendenti dal flusso e per generazione del codice.
  NLL illustra il costo dei vincoli di durata e la necessita di modellare anche i cicli infiniti.
- LLVM IR: basic block con terminatore, valori SSA e vincoli di buona formazione.
  Adatta ai backend; introdurla direttamente richiederebbe semantica SSA e cautele su poison.
- Go SSA: funzioni con blocchi, valori e successori; rappresenta anche dipendenze di memoria.
  Utile per ottimizzare; riprodurre subito l'intera infrastruttura aumenterebbe il lavoro iniziale.
Sono costi dell'adozione in HPL; nessun rimpianto viene attribuito agli autori consultati.

## Scelta progettuale
Prima CFG senza SSA, con binding esistenti, temporanei espliciti e istruzioni lineari.
Traduzione dalla IR strutturata verificata; nessuna dipendenza esterna o nuova grammatica.
Tenere il percorso AST/IR attuale come riferimento fino a equivalenza verificata.
Conservare identita dei sorgenti, ordine di valutazione, controlli numerici e cleanup degli scope.
Preservare copie di stringhe immutabili; non inventare move/borrow su tipi esistenti.
Nessun nuovo valore poison, comportamento indefinito o allocatore imposto al linguaggio.
Contratto e criteri: ../../intermediate_representation/control_flow/overview.md.

## Piano verificabile
1. Modello limitato, convertitore e verificatore interni; test su grafi validi e malformati.
2. Linearizzazione di tutti gli effetti e cortocircuiti, cleanup e benchmark di conversione.
3. Eventuale esecutore con confronto AST/IR/CFG su output, errori, input, exit code e quote.
4. Analisi di disponibilita/durata; nuove risorse soltanto con specifica e controlli completi.
Una tappa si chiude con il proprio sottoinsieme dichiarato, senza presentare il successivo come fatto.
Non modificare run-ir finche il nuovo percorso non soddisfa la tappa 3.

## Costo, limiti e reversibilita
La conversione dovra essere proporzionale al numero di nodi prodotti e archi, con memoria limitata.
Le analisi iterative richiedono limiti propri e criteri di convergenza; non promettere tempo lineare.
Non fissare una ABI o un formato binario dal dump del grafo.
Il piano si puo sostituire senza rompere HPL; nessun nome pubblico viene riservato ora.
SSA, ottimizzazioni, backend nativo e nuovo modello di errori restano lavori distinti.

## Fonti consultate il 2026-10-16
- https://rustc-dev-guide.rust-lang.org/mir/index.html
- https://rust-lang.github.io/rfcs/2094-nll.html
- https://llvm.org/docs/LangRef.html#function-structure
- https://github.com/golang/go/blob/master/src/cmd/compile/internal/ssa/README.md
