# Comando hplc

## Scopo
Avviare gli strumenti HPL con un unico eseguibile, indipendente da Cargo durante l'uso.
Nome approvato dall'utente: hplc, abbreviazione di HPL Compiler.

## Funzionamento
Compilare lo strumento con `cargo build --release --offline --bin hplc`.
Da PowerShell nella radice del progetto:
```powershell
.\target\release\hplc.exe run examples/runtime/first_program.hpl
.\target\release\hplc.exe check examples/runtime/first_program.hpl
.\target\release\hplc.exe run examples/runtime/interactive_program.hpl
.\target\release\hplc.exe --help
.\target\release\hplc.exe --version
```
Run controlla e interpreta; check controlla senza eseguire.
Check, dopo l'analisi, abbassa il programma e costruisce il grafo del flusso per controllare gli spostamenti (E1001); se l'abbassamento non è possibile il controllo resta parziale.
Lex e parse mostrano token e AST per lo sviluppo del compilatore.
Ir esegue analisi e abbassamento, poi mostra la rappresentazione tipizzata senza eseguire HPL.
Run-ir esegue il nucleo tramite IR; run mantiene il riferimento AST.
Check, ir, run e run-ir seguono #use; lex e parse leggono soltanto il file indicato.
Esempio su piu file: hplc run examples/modules/main.hpl.
Prova: .\target\release\hplc.exe run-ir examples/ir_execution/interactive_double.hpl.
Esempio: .\target\release\hplc.exe ir examples/intermediate_representation/function_sum.hpl.
Il dump sperimentale non è un formato di scambio stabile: ../../intermediate_representation/overview.md.
Limiti: `hplc run --max-steps N --max-calls N <file>` (anche run-ir); default 1000000 azioni e 128 chiamate.
Run e run-ir terminano con il valore restituito da main (0-255); altri valori danno E0409.
Errori di analisi, esecuzione e opzioni non valide: codice 1 e messaggi su stderr.
Per gli altri comandi: successo 0, errori diverso da 0 e messaggi su stderr.
Decisione: [034](../../decisions/tooling/034_codice_di_uscita_e_limiti_da_cli.md).
Il pacchetto e la libreria Rust mantengono il nome language_compiler.
La modifica del nome del binario e dei testi della CLI è reversibile e non cambia HPL.
Le prove end-to-end avviano direttamente il binario hplc, senza cargo run.

## Confini
Build non è disponibile: richiede il futuro backend di generazione del codice.
Non viene aggiunto un comando che simula la compilazione nativa.
Installazione locale: [procedura Windows](installation.md), tramite cargo install.
La cartella Cargo è già nel PATH su questa macchina; nessuna modifica alle impostazioni.
Il nome del binario non introduce dipendenze o modifiche all'architettura.
La semplice rinomina non richiede una nuova ricerca sul design del linguaggio.
Esiti e limiti delle prove: [rapporto di verifica](verification_report.md).
Icona Windows MSVC: [risorse e rigenerazione](windows_icon.md).
