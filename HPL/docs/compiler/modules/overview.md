# Caricamento e collegamento dei moduli

## Scopo
Applicare la decisione 033 ai file raggiungibili da un sorgente iniziale.

## Flusso e API
Module_system coordina lettore, lexer, parser, analisi, IR e runtime, come la CLI.
Non e una dipendenza delle fasi: queste conservano il flusso precedente.
Load_project(path, ProjectLimits) restituisce un Project con sorgenti e analisi posseduti.
Project espone diagnostiche, rendering, abbassamento ed esecuzione AST/IR con canale esplicito.
Le API gia esistenti da stringa non leggono file e rifiutano #use con E0810.
Parser/AST aggiungono importazioni con span e visibilita public delle funzioni.
Lex e parse restano sul file singolo; check, ir, run e run-ir usano il progetto.

## Radice standard in Stage 0

Il loader legge HPL_STD_ROOT alla creazione del progetto. Se configurato,
il prefisso std/ seleziona questa directory assoluta da ogni modulo.
Un errore nella libreria non attiva la ricerca di un modulo locale omonimo.
Gli import relativi interni alla libreria restano nella sua radice canonica.
Gli altri import conservano il confine del progetto. Senza configurazione
anche std/ segue la normale risoluzione locale. Limiti e controllo dei cicli
sono condivisi da tutto il grafo.

## Collegamento
Ogni file viene letto e parsato separatamente, con error recovery e limiti correnti.
Una visita iterativa in profondita rispetta l'ordine scritto delle dipendenze.
Il percorso canonico identifica un modulo; la cartella canonica iniziale delimita il progetto.
I file completati sono collegati in postordine per inizializzare prima le dipendenze.
Ogni modulo possiede una tabella dei nomi di funzione locali e pubblici importati.
Nomi interni distinti preservano scope, globali privati e risoluzione nel modulo di definizione.
I nomi dei built-in conservano i controlli precedenti; main non e esportato.
Gli indici delle arene vengono traslati; il testo sorgente non viene concatenato o riscritto.
I byte degli span occupano intervalli disgiunti nell'indice dei sorgenti,
senza cambiare righe/colonne; rendering e diagnostiche riconducono ogni intervallo al file.
La somma offset + lunghezza + separatore viene controllata prima di memorizzare ogni sorgente.
Progetti di un solo file mantengono nomi e offset precedenti.

## Risorse e complessita
ProjectLimits limita file, profondita, byte, token, nodi ed errori complessivi.
La visita non ricorre sullo stack dell'host; contatori e somme sono controllati.
Costo O(n log n + e log n), con n dimensione sorgenti/nodi e e nomi importati,
entro i limiti del grafo; memoria O(n + e), con quote logiche, non RSS o timeout.
File speciali sono rifiutati prima della lettura; nessuna scansione di cartelle o rete.
La risoluzione canonica previene uscite tramite link, senza garantire isolamento
da modifiche concorrenti del filesystem fra controllo e apertura.
Benchmark e checklist: [rapporto di verifica](verification_report.md).

## Confini
Non implementa cache incrementale, preprocessing, pacchetti o backend nativo.
Le diagnostiche non espongono i nomi interni; il dump IR e uno strumento di sviluppo.
Le API Project non accettano AST o IR arbitrari da eseguire.
