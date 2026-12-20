# Verifica del parsing numerico

## Risultati
2026-10-15: 286 test superati, 24 nuovi rispetto alle conversioni intere.
Cargo fmt --check, Clippy --offline --all-targets -D warnings e build release superati.
Esempio examples/runtime/numeric_input/age_program.hpl eseguito con input 20 e output golden 21.
La CLI verifica anche formato errato e intervallo con input abc e 40000.
Aggiornati libreria, analisi, runtime, cataloghi, specifica, glossario, roadmap e changelog.

## Correttezza e risorse
Round-trip di tutti i 65536 valori i16 e verifica degli estremi i64.
Segni, zero, zeri iniziali, vuoto, segni isolati, spazi, Unicode, NUL e prefissi verificati.
Priorità del formato: 100000 cifre con carattere finale non valido producono E0601.
100000 zeri iniziali seguiti dal valore vengono letti correttamente dalla libreria pura.
Verificati arità, tipi, risultati di ampiezze diverse, nomi riservati e soppressione delle cascate.
Verificati argomento valutato una volta, ordine delle chiamate, testo immutato e funzioni/globali.
Check non esegue il parsing; i rami non eseguiti non producono errori runtime.
E0220/E0601/E0602 confrontati col catalogo per messaggi e suggerimenti esatti.
Intervallo della chiamata verificato; dalla CLI controllati codice, riga 3 e colonna 16.
Distinti errore formato, intervallo del testo e overflow dell'aritmetica successiva.
Quote del testo riutilizzate: 1000 parsing con soli 2 byte di testo vivo ammessi.
Nessuna nuova dipendenza, unsafe o copia della stringa; parsing Rust controllato e i16::try_from.

## Prestazioni
CSV in benchmarks/results/integer_text/; ogni campione usa 10 ripetizioni.
Testo da 102/1002/10002 byte: parsing puro 1/14/135 microsecondi, risultato sempre 42 verificato.
100/1000/10000 letture numeriche e somma: 841/6677/50561 microsecondi, output verificato.
Costo lineare nei byte per parsing; runtime proporzionale al numero di letture/azioni.
Runtime precedente prima: 408/2651/25730 microsecondi.
Dopo, tre campioni: 377/4304/26468, 392/4092/26397, 385/2781/28739 microsecondi.
Variazioni fino a +62,4% nel campione da 1000 e +11,7% nel campione da 10000.
Ripetizioni motivate da queste variazioni; tutti i risultati conservati, senza selezionare il migliore.
Accettati aumenti oltre 10% per la nuova funzionalità, motivazione nella decisione 026.
I dati non isolano il costo della modifica dal rumore del sistema: regressione potenziale aperta.
Nessuna ottimizzazione introdotta e nessuna garanzia di assenza di regressione.

## Revisione
Qualità: nomi, separatori, limiti di file/cartelle e funzioni modificate riesaminati.
Velocità: due passate lineari, memoria aggiuntiva costante; intervalli prima di restringere.
Errori: catalogo, messaggi esatti, posizioni e priorità del formato verificati.
Sicurezza: quote esistenti conservate, nessun input eseguito durante check o API di risorse aggiunta.
Specifica: regole concordate nella decisione 026 prima dell'implementazione; grammatica invariata.
Manutenibilità: libreria indipendente da AST/runtime, API Rust additive e docs aggiornati insieme.
Ricerca: Rust, Go e Python con fonti ufficiali nella decisione 026.

## Confini
Non eseguiti cargo-fuzz, copertura strumentata, misure RSS, altri target o profilazione della variabilità.
Non certificata copertura di ogni ramo né sicurezza universale del processo.
Restano recupero dagli errori/EOF, float/double, altre basi e generazione nativa.
