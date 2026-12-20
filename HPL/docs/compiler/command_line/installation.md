# Installazione locale di hplc su Windows

## Scopo
Usare hplc dal terminale senza indicare il percorso del progetto.
Decisione: [032](../../decisions/tooling/032_installazione_locale_hplc.md).

## Funzionamento
Da PowerShell nella radice del progetto, con Cargo disponibile:
```powershell
cargo install --path . --offline --locked --bin hplc --root "$env:USERPROFILE\.cargo"
hplc --version
hplc --help
```
L'eseguibile viene installato in %USERPROFILE%/.cargo/bin/hplc.exe.
Questa cartella deve essere nel PATH: sulla macchina di sviluppo lo è già,
sia per il processo corrente sia nella configurazione dell'utente.
L'installazione non modifica PATH, profili della shell o associazioni dei file.
Da qualsiasi cartella, indicando un sorgente esistente:
```powershell
hplc run C:\Users\Mike\Desktop\language\examples\runtime\first_program.hpl
hplc check C:\Users\Mike\Desktop\language\examples\runtime\first_program.hpl
```
I percorsi relativi dei sorgenti sono risolti rispetto alla cartella del terminale.
Ripetere il comando cargo install dopo modifiche al compilatore per aggiornare la copia.
Per rimuovere esclusivamente il pacchetto installato:
```powershell
cargo uninstall language_compiler --root "$env:USERPROFILE\.cargo"
```
Non viene usato --force: eventuali collisioni devono essere esaminate.

## Confini
Procedura locale da sorgente, senza download con --offline e senza privilegi amministrativi.
Su altre macchine una cartella assente dal PATH richiede configurazione separata.
Non installa l'estensione VS Code e non aggiunge hplc build.
Non distribuisce programmi HPL nativi: run e run-ir restano interpreti.

## Verifica del 2026-10-15
Installato hplc 0.1.0 in C:/Users/Mike/.cargo/bin, senza cambiare il PATH.
Da C:/Users/Mike/Desktop verificati --version, --help, check, run e run-ir.
Run stampa l'esempio first_program; run-ir con input 12 stampa Numero? Doppio: 24.
Tutti terminano con codice 0; SHA-256 installato identico al binario release.
Suite Rust: 395 test superati; nessuna modifica al codice, alle dipendenze o agli algoritmi.
Benchmark non ripetuti: il binario installato è una copia identica, senza variazioni prestazionali introdotte.
Nessun nuovo input, privilegio amministrativo o API di sistema esposta al codice HPL.
Altri utenti, macchine e sistemi operativi non verificati; copertura strumentata e fuzzing non ripetuti.
Moduli aggiunti successivamente: [contratto](../modules/overview.md).
