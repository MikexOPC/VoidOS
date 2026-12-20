# Icona dello strumento Windows

## Scopo
Associare a hplc.exe il logo fornito in src/icon/HPL.png.

## Funzionamento
Il file derivato src/icon/hpl.ico contiene PNG a 16/24/32/48/64/128/256 pixel.
Tools/windows/export_icon.ps1 rigenera ICO dal PNG usando System.Drawing di Windows.
Build.rs compila hpl_icon.rc con rc.exe del Windows SDK e collega la risorsa solo a hplc.
La risorsa compilata viene scritta in OUT_DIR; Cargo la rigenera quando cambiano ICO o RC.
Rc.exe viene cercato tramite HPLC_RC, PATH, poi Windows Kits/10/bin installati.
Non sono aggiunte crate o dipendenze scaricate; Windows SDK è già presente su questa macchina.
In caso di modifiche al PNG, rigenerare ICO prima della build con lo script.
Esempio PowerShell dalla radice del progetto:
`./tools/windows/export_icon.ps1 -SourcePath src/icon/HPL.png -IconPath src/icon/hpl.ico`.
Poi eseguire `cargo build --release --offline --bin hplc`.

## Confini
Integrazione attiva solo per target Windows MSVC; sugli altri target la build salta l'icona.
Nessuna associazione globale dei file .hpl, modifica al PATH o installazione nel sistema.
Nessuna modifica a sintassi, semantica o prestazioni del runtime: benchmark non pertinente.
Si tratta di confezionamento del binario, non di una nuova feature del linguaggio.
Fonti: Cargo build scripts e Microsoft ICON resource, consultate il 2026-10-15.
- https://doc.rust-lang.org/cargo/reference/build-scripts.html
- https://learn.microsoft.com/en-us/windows/win32/menurc/icon-resource
Decisione: docs/decisions/tooling/027_icona_windows.md.
