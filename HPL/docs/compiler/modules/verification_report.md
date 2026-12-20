# Verifica dei moduli locali, 2026-10-16

## Scopo e modifica
Decisione 033 approvata: #use, public e grafo dei file senza concatenazione del testo.
Nuovi moduli Rust in src/module_system; AST/parser/lexer conservano import e visibilita.
CLI check/ir/run/run-ir usa Project; lex/parse restano sul singolo sorgente.
Analisi, abbassamento ed esecutori riusano gli AST collegati; API da stringa isolate dai file.
Esempio eseguibile: examples/modules/main.hpl e calcoli.hpl, output Risultato: 42.
Fixture equivalente e output atteso in tests/end_to_end/modules/.
Specifica, grammatica unica, catalogo errori, glossari, roadmap e changelog aggiornati.

## Correttezza ed errori
51 nuovi test in tests/module_system; suite totale 446 superata.
Confronto AST/IR di output, diagnostiche complete, byte scritti e input consumato.
Verificati scope privati, globali di definizione, omonimi, shadowing, ricorsione e ordine argomenti.
Verificati inizializzazione in profondita, dipendenza condivisa unica e percorsi relativi annidati.
Cicli diretti/indiretti, nomi in conflitto, assenza di riesportazione e main importato rifiutati.
Preservati controlli di duplicati, nomi riservati, tipi, overflow e globali non inizializzati.
E0801-E0810 hanno test dei messaggi/suggerimenti esatti; rendering controllato su sorgenti originali.
Parser recupera dopo direttive malformate e mantiene gli errori sintattici nelle API da stringa.
CLI verificata anche con cartella corrente esterna, check/ir senza inizializzazioni o stdin.

## Sicurezza
Nessuna dipendenza, unsafe, accesso alla rete o nuova API di filesystem nel linguaggio.
Verificati file assenti, directory, encoding, BOM/CRLF/Unicode, percorsi assoluti/.. e stream Windows.
Su Windows: casing equivalente deduplicato; junction fuori progetto rifiutata.
Verificati 128 file, catene profonde, cammini gia completati e limiti aggregati byte/token/nodi.
Quote runtime condivise e nessun effetto in presenza di errori statici.
Troncamenti e prefissi ostili deterministici controllano progresso e limite diagnostiche.
Rischio di modifica concorrente fra controllo e apertura: ../../security/modules/overview.md.

## Velocita
Modules_throughput: dieci pipeline complete per caso, con file gia generati, I/O del sorgente incluso.
Tre campioni, mediane totali check/AST/IR in microsecondi:
| File | Check | AST | IR |
| --- | --- | --- | --- |
| 1 | 4092 | 2148 | 1904 |
| 8 | 28062 | 22198 | 21936 |
| 32 | 110704 | 95818 | 87007 |
| 128 | 347620 | 357716 | 415878 |
Primo riferimento per questa nuova pipeline; nessuna precedente implementazione multifile.
Runtime_throughput invariato: un campione prima, quattro dopo senza test concorrenti.
Mediane run su 100/1000/10000 iterazioni: 434,5/2980,5/26267 microsecondi,
contro 395/2672/28477 prima: +10,0%/+11,5%/-7,8%; dieci esecuzioni per misura.
Check: 271/102/91 contro 203/86/84 microsecondi; campioni molto brevi e variabili.
Aumenti >10% giustificati nella decisione 033: costo assoluto breve e beneficio della feature;
non si attribuisce una causa non misurata e non si promette assenza di regressioni.
Campione eseguito insieme ai test conservato separatamente, escluso dalle mediane.
Risultati completi: benchmarks/results/modules/2026_10_16_project.csv e 2026_10_16_runtime.csv.
Nessuna ottimizzazione; tabelle ordinate, dipendenze deduplicate prima di importare i nomi.
Una sola tabella dei nomi visibili vive durante il collegamento, oltre alle dichiarazioni totali.
Costo O(n log n + e log n), memoria O(n + e), con i limiti del progetto.

## Checklist e confini
Qualita: nomi espliciti, separatori, formatter e limiti strutturali controllati.
Velocita: misure prima/dopo conservate; nessun confronto con compilatori nativi.
Errori: codici/posizioni/test; errori statici impediscono esecuzione e dump parziale.
Sicurezza: input ostili e quote verificati; nessuna ricorsione host per il grafo.
Specifica: regole approvate, grammatica e comportamento coerenti nei casi verificati.
Manutenibilita: coordinamento esterno alle fasi, senza dipendenze circolari; docs aggiornati.
Ricerca: Rust, Go e Zig, con fonti primarie e costi distinti nella decisione 033.
Non verificati RSS, copertura strumentata, fuzzing con coverage, gara sul filesystem o altri OS.
Rami di overflow dei contatori e guasti del disco dopo apertura non forzati dai test.
Pacchetti, classi, globali public, alias, cache incrementale e compilazione nativa restano esclusi.

## Esiti finali
Cargo test --offline --quiet: 446 test verdi; formatter e Clippy con warning vietati superati.
Audit: 150 righe/file, 30/funzione, 6 file/cartella, docs entro 80 righe; link e separatori verificati.
Cargo install --path . --offline --locked --bin hplc aggiorna la copia nel PATH esistente.
Binario installato verificato nel contesto normale con check/run/run-ir/ir; SHA-256 uguale alla release.
Aiuto aggiornato; nella shell con restrizioni di Codex la lettura restituisce E0001,
non riprodotto nelle stesse prove fuori da tale shell; causa specifica non isolata.
