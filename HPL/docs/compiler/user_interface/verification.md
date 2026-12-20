# Verifica di componenti, massimizzazione e anteprima

## Deliverable
Componenti Sidebar e Chat in file HPL separati, importati dall'esempio composition/main.hpl.
La forma window("App", w, h -> mw, mh) configura il canvas massimizzato Windows.
Scripts/ui/preview.ps1 ricompila sui salvataggi e riapre l'app con stato iniziale.
Ricerca e decisioni sono registrate nelle 058 e 059, con sintassi approvata dall'utente.

## File interessati
Src/ui/components gestisce raccolta, import ed espansione; window_parser legge le dimensioni.
I percorsi semantico, IR e backend collegano ui_maximized_size al runtime.
Self_host/hplc_ui.hpl e hplc_stmt.hpl implementano la corrispondente pipeline HPL.
Le copie C del runtime Win32 aggiornano canvas, blit e coordinate del mouse.
Scripts/ui contiene anteprima, regressioni dei due compilatori e misura dei componenti.
Esempi, specifica, grammatica EBNF, glossario, catalogo errori e changelog aggiornati.

## Verifiche automatiche
Suite Rust completa con 741 test passati, zero falliti e un test junction escluso come da handoff.
Dopo l'aggiornamento delle posizioni diagnostiche, ripetuti 10 unitari UI e 3 end-to-end.
Bootstrap Stage 3 identico, prefisso SHA256 10FEF7C9F05DF10E, durata 118,46 s.
Suite di parità completa in 38,70 s, con 33 check e nove confronti di esecuzione identici.
Due UI precedenti verificate headless; la composizione verificata su entrambi i compilatori.
Quaranta negativi precedenti e sette nuovi negativi UI per ciascun compilatore verificano check/build.
I nuovi negativi coprono duplicati, ricorsione, nomi riservati/ignoti e dimensioni non valide.
Unitari aggiuntivi verificano limiti di annidamento e numero delle definizioni.
Cargo fmt e Clippy all-targets con -D warnings superati; warning ambientali sugli hard link.
Whitespace verificato con cr-at-eol; contenuto delle copie del runtime C confrontato identico.

## Verifiche della finestra reale
Osservati Sidebar e Chat composti nella stessa finestra e contatore aggiornato da OnClick.
Il contatore è passato da 0 a 1 in finestra normale e da 1 a 2 dopo massimizzazione.
Il ripristino ha mantenuto il valore 2 e la disposizione della finestra normale.
L'anteprima ha aggiornato un componente HPL e uno stile HPLS dopo il salvataggio.
Un duplicato ha prodotto E1402 mantenendo aperto il processo della versione valida.
Dopo correzione è stata avviata una nuova versione.
Verificati rimozione delle generazioni precedenti e chiusura con Q, con pulizia degli output.
Lancio verificato anche con progetto e directory corrente esterni al repository, in cartella temporanea.

## Misure
Prima baseline di check su 1, 5 e 20 istanze, tre ripetizioni e avvio processo incluso.
Mediane Stage 0 pari a 54,23 / 66,21 / 83,96 ms.
Mediane self-hosted pari a 48,16 / 62,75 / 50,54 ms.
Campioni e hash in benchmarks/results/user_interface/20261219_232527_components.json.
I campioni sono variabili; confronto storico, picco di memoria e latenza di rendering restano aperti.

## Revisione e limiti
Funzioni nuove con nomi espliciti e separatori; nuovi file sorgente sotto 150 righe.
La raccolta e l'espansione HPL usano lookup lineare su un massimo di 64 definizioni.
L'espansione limita byte, iterazioni e profondità prima della visita ricorsiva della UI.
Il runtime C esistente isola gli accessi al framebuffer; dimensioni e prodotti sono controllati.
Gli ID restano condivisi e i callback usano lo scope del punto di istanziazione.
Gli import self-hosted e la mappatura delle posizioni nel sorgente espanso richiedono altro lavoro.
Copertura strumentata e fuzzing del nuovo preprocessore restano da eseguire.
Restano i superamenti strutturali preesistenti di moduli e funzioni, documentati nel percorso self-hosted.
La grammatica EBNF unica raggiunge 92 righe, oltre il limite documentale di 80; conserva produzioni leggibili nello stesso riferimento.
Un arresto forzato dell'host può lasciare file temporanei; Q è il percorso di chiusura verificato.
