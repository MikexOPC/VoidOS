# Verifica di string e getline

## Risultati
2026-10-15: 239 test superati, 34 in più rispetto al comando hplc.
Cargo fmt --check, Clippy --offline --all-targets -D warnings e build release verificati.
Hplc.exe run esegue interactive_program.hpl con input Ada e output golden esatto.
Eseguito anche il binario release da PowerShell con input nella pipeline.
Check sullo stesso programma passa senza leggere input o stampare il prompt.
Esempio in examples/runtime e fixture in tests/end_to_end/input_output confrontati automaticamente.

## Correttezza ed errori
String in dichiarazioni, assegnazioni, const, parametri, risultati, globali e scope.
Confronti per contenuto, niente normalizzazione Unicode o conversioni implicite.
Rifiutati tipi incompatibili, incremento, aritmetica, ordine e condizioni su string.
Letture multiple, righe vuote, ultima riga senza newline, LF/CRLF e CR isolato verificati.
UTF-8 non valido, EOF e guasti simulati di lettura/scrittura producono gli errori previsti.
E0501-E0505 verificati con messaggi e suggerimenti esatti; intervallo di getline verificato.
Un canale osserva il prompt già scritto prima di soddisfare la lettura.
I testi prodotti prima di un errore restano nell'output raccolto e sul canale.

## Risorse e robustezza
Quote nulle, limiti esatti in byte UTF-8, terminatori e quota testuale residua verificati.
Riuso di scope e frame per 1000 iterazioni con soli 3 byte di testo ammessi.
Copie per valore condivise non duplicano la quota né consentono modifiche dell'originale.
Input da 2 MiB rifiutato senza copiare il buffer e senza consumarlo.
UTF-8 e CRLF attraversano buffer da 1 a 8 byte; letture Interrupted vengono ritentate.
Priorità dei limiti indipendente dalla capacità del buffer, con regressione dedicata.
Nessuna nuova dipendenza o unsafe; quote di byte vive gestite anche al rilascio dell'ultimo Rc.

## Prestazioni
CSV conservati in benchmarks/results/strings_and_input/.
Input_throughput, 10 ripetizioni: 100/1000/10000 righe, 1140/11864/116630 microsecondi.
Il carico legge Ada, confronta stringhe, conta e verifica l'output; crescita approssimativamente lineare.
Runtime precedente: 351/2482/23094 contro 313/2114/21337 microsecondi, fino a +17,4%.
Variazioni oltre 10% accettate e motivate nella decisione 024 per il nuovo supporto di valori/I/O.
Campioni raccolti in momenti diversi: non isolano il costo della modifica dal rumore del sistema.
Nessuna ottimizzazione introdotta; non dimostrata assenza di regressione.

## Revisione
Qualità: nomi, separatori, dimensioni dei file/cartelle, funzioni modificate e duplicazioni riesaminati.
Velocità: lettura/decodifica/confronto lineari nei byte; condivisione dei valori a costo costante.
Errori: cataloghi aggiornati, messaggi esatti e posizioni verificate nei casi descritti.
Sicurezza: crescita limitata e testo immutabile; nessun accesso implicito a file, rete o processi.
Specifica: decisione e regole approvate prima del codice; grammatica chiarita per il risultato string.
Manutenibilità: API, CLI, docs, glossario, changelog, esempi e test aggiornati insieme.
Ricerca: Rust, Python e Go con fonti ufficiali nella decisione 024.

## Confini
Non eseguiti cargo-fuzz, copertura strumentata, misure RSS o prove su altri sistemi operativi.
Non verificata ogni interruzione/guasto parziale del sistema operativo: simulati guasti dei canali.
Quote logiche, senza timeout automatico durante l'attesa dell'utente o garanzia universale contro OOM.
Restano concatenazione, conversioni, recupero da EOF, backend e modello della memoria freestanding.
