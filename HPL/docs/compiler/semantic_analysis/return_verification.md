# Verifica della forma dei return

## Scopo e risultati
Intervento del 2026-10-15: controllo dei return espliciti nelle funzioni ordinarie.
98 test passati; E0209 ed E0210 verificati con messaggi e suggerimenti esatti.
Cargo fmt --check e Clippy --all-targets -D warnings superati.
Intervallo del return verificato; casi con blocchi, if, while e for.
Verificati firma distinta per funzione, limite errori e sequenza di 10000 return non validi.
Fixture CLI valida e non valida; preservate le due forme concordate di main.
Nuovo modulo privato function_context sostituisce loop_context e ne riusa la visita.
Nessuna dipendenza, unsafe o API pubblica aggiunta; nessun programma HPL eseguito.

## Prestazioni
Risultati salvati in benchmarks/results/return_checks/, 50 ripetizioni in release.
Nuovo carico: 100/1000/5000 funzioni, 3890/39890/203890 byte.
Tempi check: 11069/100475/551947 microsecondi; misura iniziale, senza baseline precedente.
Carico semantico invariato: check 8327/81913/895457 contro 7042/79034/791320 precedenti.
Variazioni: +18,2%/+3,6%/+13,2%; parse invariato varia +14,0%/-0,8%/+17,1%.
Prima misura contemporanea alla suite; ripetuta senza test concorrenti.
Ripetizione: check 6028/85760/1089633, parse 5251/57954/611767 microsecondi.
Le oscillazioni del parser invariato impediscono di attribuire il delta ai soli nuovi controlli.
Gli aumenti oltre 10% sono documentati e accettati per il controllo aggiunto nella stessa visita.
Non è dimostrata assenza di regressione: serviranno misure controllate prima di ottimizzare.
La visita del contesto resta O(n) tempo e O(n) memoria, limitata dai nodi del parser.
Il controllo completo resta O(n log n) per i nomi; picco di memoria non misurato.

## Limiti e revisione
Qualità: nomi, separatori, limiti di file/funzioni/cartelle e duplicazione riesaminati.
Velocità: nessuna visita o allocazione aggiuntiva per return; misure e limiti riportati sopra.
Errori: codici documentati, posizione e messaggi testati; nessun crash nei campioni verificati.
Sicurezza: mantenuti limiti di sorgente, nodi ed errori; visita iterativa, nessun unsafe.
Specifica: applicate decisioni 007/013/019; main non riceve una nuova semantica.
Manutenibilità: dipendenze invariate; docs, changelog, esempi e test aggiornati.
Ricerca: decisione 019 confronta Rust, Go e Lua, con fonti ufficiali.
Non verificati tipo del risultato, percorsi senza return, runtime, cleanup o codice irraggiungibile.
Copertura strumentata e cargo-fuzz non eseguiti; nessuna garanzia di copertura di ogni ramo.
