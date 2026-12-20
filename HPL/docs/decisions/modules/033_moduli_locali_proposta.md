# 033: moduli locali, approvati il 2026-10-15

## Problema e stato
Separare funzioni riutilizzabili dal file con main, mantenendo privati i dettagli interni.
Serve agli autori di programmi con piu file; non richiede il backend nativo.
Regole approvate dall'utente il 2026-10-15 prima dell'implementazione.
Termini: ../../language_specification/modules/glossary.md.

## Confronto verificato
- Rust: mod organizza moduli, use introduce nomi, pub regola la visibilita.
  Distingue organizzazione e accesso e offre alias, gruppi e riesportazioni.
  Le importazioni con * hanno regole di conflitto e shadowing articolate.
  Il riferimento documenta cambiamenti ai percorsi fra le edizioni 2015 e 2018.
- Go: importa pacchetti, normalmente qualificando gli accessi con il nome del pacchetto.
  I nomi esportati iniziano con una maiuscola; importazioni cicliche vietate.
  La qualificazione distingue i nomi; import . li rende direttamente visibili nel file.
  HPL dovrebbe introdurre accessi qualificati o regole di conflitto per adottare questo modello.
- Zig 0.15.2: @import aggiunge un file se non gia incluso e accetta percorsi relativi
  al file importatore oppure nomi di moduli configurati nel sistema di build.
  L'importazione esplicita facilita la composizione; nomi di moduli e percorsi
  richiedono regole di risoluzione distinte, non necessarie per il primo HPL.
Questi sono costi progettuali e regole documentate, non rimpianti attribuiti agli autori.
Non sono stati verificati rimpianti dei progettisti nelle fonti consultate.

## Scelta proposta
Un file e un modulo; #use "file.hpl"; importa direttamente le sue funzioni public.
Preferire la semplicita iniziale alla qualificazione di Go/Zig e alla varieta di Rust.
Nessuna riesportazione implicita; conflitti espliciti invece di precedenze nascoste.
Regole complete: ../../language_specification/modules/local_modules_proposal.md.
Gli importatori non ricevono funzioni private, variabili globali o main.
Le funzioni conservano l'accesso ai nomi del modulo che le definisce.
Non e inclusione testuale: ogni file viene analizzato separatamente.
Il collegamento dell'AST assegna nomi interni distinti per modulo prima dell'analisi.
Le chiamate importate puntano al nome interno della definizione pubblica originale.
Un indice dei sorgenti assegna intervalli di byte disgiunti, mantenendo riga e colonna locali.
Il renderer riconverte gli intervalli nel file originale; AST e IR conservano l'identita.
Gli offset dei nodi sono rimappati durante il collegamento, senza riscrivere testo sorgente.
Le API da stringa restano isolate dal filesystem e rifiutano importazioni senza contesto file.

## Costi, rischi e reversibilita
Richiede identita del file nelle posizioni diagnostiche, grafo limitato e scope per modulo.
AST, analisi e IR devono conservare tali identita; entrambi gli esecutori vanno confrontati.
L'importazione di tutte le funzioni public puo creare nuovi conflitti quando un modulo cresce.
La prima versione li segnala; alias e import selettivi richiederebbero nuova approvazione.
Public non promette build piu veloci: tutti i moduli raggiungibili vengono controllati.
Caricare ogni file una sola volta evita duplicazioni, non offre una cache incrementale.
Nessuna nuova dipendenza esterna prevista; nessun accesso alla rete.
Misure runtime: mediana 1000 iterazioni +11,5% contro un solo campione precedente,
pari a circa 31 microsecondi in piu per esecuzione; 10000 iterazioni -7,8%.
Scelta: accettare il costo/variabilita osservato per introdurre i moduli, senza ottimizzazioni
speculative; check breve ha aumenti >10%, ma nell'ordine di pochi microsecondi per analisi.
Non e dimostrata la causa: confronto limitato e campioni completi nel rapporto dei moduli.
La proposta si puo cambiare prima del codice; dopo l'adozione cambiare sintassi
richiede aggiornare specifica, esempi e programmi esistenti.

## Fonti
- https://doc.rust-lang.org/reference/items/use-declarations.html
- https://doc.rust-lang.org/reference/visibility-and-privacy.html
- https://go.dev/ref/spec#Import_declarations
- https://go.dev/ref/spec#Exported_identifiers
- https://ziglang.org/documentation/0.15.2/#import
