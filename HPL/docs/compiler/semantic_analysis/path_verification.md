# Verifica dei percorsi di ritorno

## Risultati e scopo
Intervento del 2026-10-15, decisione 020 approvata prima del codice.
114 test superati, inclusi messaggio e suggerimento E0211 esatti e intervallo del corpo.
Cargo fmt --check e Clippy --all-targets -D warnings superati.
Verificati rami true/false/non letterali, cicli con e senza break e continue irraggiungibili.
Verificati break consumati dal ciclo interno e controlli attivi nel codice irraggiungibile.
Verificati limite errori, blocco con 10000 dichiarazioni e fixture CLI valide/non valida.
Main e void esenti; nessuna valutazione di espressioni o esecuzione dei programmi.
AST e API pubbliche invariati; nuova visita iterativa e tabella per indice di istruzione.

## Prestazioni
Risultati release in benchmarks/results/return_paths/, 50 ripetizioni.
Carico funzioni, 100/1000/5000: 18306/201020/819310 microsecondi.
Precedente: 11069/100475/551947; aumenti +65,4%/+100,1%/+48,4%.
Nuova visita O(n) e tabella O(n), allocata solo in presenza di funzioni con risultato.
Carico main senza risultato: check 11025/109005/1269626 microsecondi.
Precedente prima misura: 8327/81913/895457; il parser invariato varia anch'esso fortemente.
Parse precedente 4925/55338/497789, attuale 9525/73110/831990.
Non si può attribuire tutta la variazione al controllo dei percorsi.
Gli aumenti oltre 10% sono accettati per la nuova analisi obbligatoria approvata.
Sul carico maggiore di funzioni, media check circa 16,4 ms per 5000 funzioni.
Non è un'ottimizzazione e non dimostra stabilità delle prestazioni; picco di memoria non misurato.
Controllo complessivo O(n log n) per la risoluzione dei nomi.

## Revisione e limiti
Qualità: nomi, separatori, limiti di file/funzioni/cartelle e duplicazione verificati.
Velocità: costo e benchmark dichiarati; nessun cambiamento di algoritmo non misurato.
Errori: codice e messaggio documentati; nessun panic nei casi verificati.
Sicurezza: visita non ricorsiva, memoria limitata dai nodi del parser, nessun unsafe o dipendenza.
Specifica: regole concordate nell'ultima risposta dell'utente; nessuna scelta semantica implicita.
Manutenibilità: docs, glossario, changelog, esempi e test aggiornati.
Ricerca: Go, Java e Rust con fonti ufficiali nella decisione 020.
Non verificati tipi dei risultati, divergenza delle chiamate, runtime o terminazione generale.
Non eseguiti copertura strumentata e cargo-fuzz; non certificata copertura di ogni ramo.
