# Parità del compilatore self-hosted

## Scopo
Rendere ripetibili i controlli degli esempi e il confronto Stage 0/Stage 2.

## Funzionamento
Dalla radice del progetto, con toolchain C disponibile nel PATH:

```powershell
cargo build --offline --bin hplc
powershell -NoProfile -File scripts/bootstrap.ps1 -ForceBootstrap
pwsh -NoProfile -File scripts/test_self_host_parity.ps1
```

Richiede Windows, PowerShell 7 e clang, come la compilazione nativa esistente.
Stage 0 è target/debug/hplc.exe, Stage 2 è build/hplc_self.exe.
Ricostruire entrambi prima della verifica evita risultati da eseguibili obsoleti.
Il bootstrap seleziona il binario Rust più recente tra debug e release.
La suite trova ricorsivamente tutti i sorgenti .hpl in examples, in ordine stabile.
Solo ownership/use_after_move.hpl deve fallire, con exit 1 e diagnostica esatta.
Confronta exit code e stdout ordinalmente su nove programmi compilati da entrambi:
array_basics, struct_basics, buffer_basics, integer_conversions, first_program,
modules/main, boolean_conditions, variable_scopes e full_language_tour.
Compila first_window e agent_layout con Stage 2 e li esegue per cinque frame.
Esegue anche self_host/test_assignment_types.ps1 per diagnostiche E0215 e build negative.
Ogni processo riceve HPL_UI_HEADLESS_FRAMES=5 e stdin chiuso.
Stdout e stderr sono letti asincronamente per evitare blocchi sui buffer pieni.
Il timeout predefinito è 120 secondi per processo, configurabile con -TimeoutSeconds.
Un timeout termina il processo e i discendenti e fa fallire la suite.
Ogni esecuzione usa una directory univoca in build, rimossa anche in caso di errore.
Prima della rimozione viene verificato che il percorso sia interno a build.
Un errore interrompe la suite e restituisce un codice di uscita diverso da zero.
L'output riporta conteggi e durata complessiva per confronti locali.

## Confini
La durata della suite misura anche compilazione e avvio dei processi.
I benchmark del compilatore restano nelle suite dedicate in benchmarks.
Input interattivo, interazione grafica, fuzzing e copertura strumentata restano aperti.
Il confronto differenziale riguarda stdout ed exit code.
I compilatori devono essere costruiti separatamente con i comandi sopra.

## Verifica del 18 dicembre 2026
- Check 30/30, confronto 9/9, UI 2/2; suite completata in 36,38 secondi.
- Bootstrap Stage 3 identico, prefisso SHA256 3F264955BDCCBD1E; 119,27 secondi.
- Cargo test offline: 728 passati, zero falliti, un test junction escluso come da handoff.
- Cargo fmt e Clippy all-targets con -D warnings completati.
- Warning ambientali della cache incrementale sugli hard link presenti.
- Verificati timeout, cattura separata stdout/stderr ed exit code 7 del runner.
- Verificata pulizia delle directory isolate e git diff --check.

## Revisione
- Qualità: nomi espliciti, soli separatori, file sotto 150 righe, funzioni sotto 30.
- Struttura: sotto sei file nelle nuove cartelle, massimo tre livelli di indentazione.
- Responsabilità: runner condiviso, orchestrazione separata; assenti duplicati e codice morto.
- Velocità: lettura asincrona degli output, scansione ordinata O(n log n) degli esempi.
- Benchmark prestazionali e confronto con una baseline precedente ancora da eseguire.
- Errori: negativo verificato con posizione e messaggio esatti; fallimenti propagati.
- Sicurezza: timeout e pulizia confinata verificati; nessun nuovo unsafe o dipendenza.
- Robustezza: fuzzing e copertura dei rami del runner ancora da misurare.
- Specifica: usati soltanto programmi esistenti, semantica e sintassi conservate.
- Manutenibilità: docs, changelog e suite aggiornati; terminologia del glossario esistente.
- Ricerca: intervento di regressione su comportamento esistente, senza feature del linguaggio.
