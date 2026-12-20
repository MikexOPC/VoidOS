# 027: icona Windows dello strumento

## Contesto e scelta
2026-10-15: l'utente chiede di usare il logo già fornito in src/icon/HPL.png.
Associare il logo al binario Windows MSVC hplc.exe, conservando il PNG originale.
Preparazione ordinaria di un asset, senza nuove funzionalità del linguaggio.
Problema risolto: riconoscere visivamente lo strumento in Windows.

## Opzioni e motivazione
Una semplice immagine accanto all'eseguibile non lo dota di una risorsa ICON.
Un collegamento personalizzato richiederebbe configurazione locale e non seguirebbe il binario.
Scelto ICO a sette dimensioni, risorsa RC compilata e incorporata dal linker.
Build.rs usa il compilatore risorse rc.exe del Windows SDK già installato con gli strumenti MSVC.
La nuova dipendenza di build è lo strumento SDK locale; nessuna crate o pacchetto scaricato.
Evitate dipendenze Rust aggiuntive per una risorsa statica.
System.Drawing di Windows viene usato solo dallo script di rigenerazione dell'ICO.
La build usa l'ICO versionato e non richiede PowerShell o conversione dell'immagine a ogni build.

## Conseguenze e confini
Rigenerare hpl.ico con tools/windows/export_icon.ps1 quando cambia il PNG.
Build attiva su Windows MSVC; altri target saltano questa integrazione.
OUT_DIR contiene la risorsa compilata, senza modificare sorgenti durante Cargo build.
Rc.exe individuato con HPLC_RC, PATH o SDK nelle cartelle standard di Windows.
Se lo SDK manca, la build Windows MSVC richiede installazione dello strumento o HPLC_RC.
Nessuna associazione globale .hpl, modifica del registro o accesso a rete introdotto.
La scelta è reversibile eliminando il collegamento della risorsa e lo script di build.
Il linguaggio e le prestazioni dell'esecutore non cambiano; benchmark non applicabile.

## Fonti ufficiali
- https://doc.rust-lang.org/cargo/reference/build-scripts.html
- https://learn.microsoft.com/en-us/windows/win32/menurc/icon-resource

## Verifiche
Release compilata; ICO con sette immagini, icona estratta da Windows e verificata visivamente.
Versione hplc 0.1.0 ancora eseguibile; suite, formatter e Clippy rieseguiti.
Non verificati cache di Esplora file, target Windows GNU, altri OS o SDK assente.
