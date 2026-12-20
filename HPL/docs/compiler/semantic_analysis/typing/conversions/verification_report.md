# Verifica delle conversioni intere

## Risultati
2026-10-15: 262 test superati, 23 in più rispetto al supporto string/getline.
Cargo fmt --check, Clippy --all-targets -D warnings e build release verificati.
Programma examples/runtime/conversions/integer_conversions.hpl eseguito dalla CLI.
Output confrontato esattamente con integer_conversions.stdout.
Aggiornati hplc.exe, specifica, catalogo, esempi, roadmap e changelog.

## Correttezza
Ampliare, restringere e mantenere il tipo preserva il valore quando rappresentabile.
Verificati minimi/massimi i16 e i64, segno negativo, zero e valori esterni a i16.
Verificati arità, bool/string/void rifiutati, assegnazioni incompatibili e assenza di conversioni implicite.
Contesto dei letterali dalla destinazione solo in assenza di un tipo intero inferibile.
Argomenti con variabili o risultati di funzioni conservano il tipo del loro calcolo.
Check non esegue int(i64(40000)); run produce E0403 soltanto se raggiunge la chiamata.
Effetti collaterali singoli e ordine sinistra/destra verificati con contatori e output.
Conversioni annidate, globali, parametri e risultati verificati.
E0403 evidenzia la conversione completa; la CLI verifica file, riga e colonna.
E0219 confrontato esattamente col catalogo, con intervallo della definizione riservata.
Nomi sconosciuti e void non causano errori secondari della conversione.

## Risorse e prestazioni
10000 conversioni in un'espressione piatta senza ricorsione dell'host.
200 conversioni annidate rifiutate dal limite del parser con E0113.
Nessun nuovo stack, buffer dinamico o limite da aggirare; azioni Call già limitate.
Controlli dell'intervallo tramite try_from, senza troncamento o saturazione.
CSV salvati in benchmarks/results/integer_conversions/.
Conversion_throughput, 10 ripetizioni: 100/1000/10000 iterazioni, tre conversioni per iterazione.
Run: 771/5851/54451 microsecondi; check: 306/106/114 microsecondi.
Ogni esecuzione verifica la somma dei valori convertiti; crescita compatibile col carico lineare.
Runtime precedente: 380/2745/26337 contro 407/3665/26963 microsecondi prima dell'intervento.
Nessuna regressione oltre 10% nei campioni run; tempi di analisi piccoli e variabili.
Campioni singoli in momenti diversi: non dimostrano accelerazione o assenza universale di regressione.

## Revisione
Qualità: nomi, separatori, dimensioni di file/cartelle e funzioni modificate controllati.
Velocità: riconoscimento delle conversioni e controllo numerico a costo costante, argomento escluso.
Errori: codici esistenti riusati; E0219 documentato e verificato con messaggio esatto.
Sicurezza: nessun unsafe, nuova dipendenza, esecuzione durante check o aritmetica non controllata.
Specifica: regole approvate nella decisione 025 prima dell'implementazione.
Manutenibilità: helper privati e chiamate runtime separati; contratti pubblici di check/run invariati.
Ricerca: Rust/Go/Zig, fonti ufficiali nella decisione 025.

## Confini
Non verificati conversioni decimali/testuali, altri target, copertura strumentata, RSS o cargo-fuzz.
Il successo di check non certifica tutti gli altri tipi del linguaggio.
Nessuna generazione nativa o gestione recuperabile degli errori introdotta.
