# 032: installazione locale di hplc

## Problema e destinatari
Chi prova HPL deve poter usare hplc da qualsiasi cartella senza conoscere target/release.
La soluzione riguarda la distribuzione dello strumento, senza cambiare il linguaggio.

## Confronto verificato
- Rust/Cargo installa gli eseguibili in bin sotto una radice configurabile.
  Riusa build e metadati di Cargo; la cartella deve essere nel PATH.
  Il limite operativo documentato è che un'installazione locale non si aggiorna da sola.
- Go install usa GOBIN oppure GOPATH/bin, separando destinazione e sorgenti.
  Permette di scegliere una cartella già nel PATH; configurare quella sbagliata
  può lasciare il comando non raggiungibile, come chiarisce il tutorial ufficiale.
- .NET distingue strumenti globali, locali con manifesto e percorsi personalizzati.
  Offre isolamento per progetto; aggiunge concetti non necessari per un solo binario HPL.
  I percorsi personalizzati richiedono gestione esplicita del PATH.
Non sono stati verificati rimpianti dei progettisti; questi sono limiti operativi,
non giudizi attribuiti ai rispettivi autori.

## Decisione
Usare cargo install --path . --offline --locked --bin hplc.
Su questa macchina la radice esplicita è %USERPROFILE%/.cargo, già nel PATH utente.
Non usare --force: una collisione con un binario non gestito deve restare un errore.
Non creare installer, launcher, dipendenze o modifiche al registro Windows.
Ripetere la stessa procedura dopo modifiche al compilatore.

## Conseguenze e costo
Serve Rust per costruire/installare da sorgente; l'uso del binario non richiede Cargo.
Il costo è documentazione e una copia installata, senza nuovo codice da mantenere.
La scelta è reversibile con cargo uninstall e non cambia sintassi, semantica o ABI.
Un futuro pacchetto precompilato potrà affiancarla con una decisione propria.
Non aggiunge build nativo HPL, moduli o aggiornamenti automatici.

## Fonti
- https://doc.rust-lang.org/cargo/commands/cargo-install.html
- https://doc.rust-lang.org/book/ch14-04-installing-binaries.html
- https://go.dev/doc/tutorial/compile-install
- https://learn.microsoft.com/en-us/dotnet/core/tools/global-tools
- https://learn.microsoft.com/en-us/dotnet/core/tools/dotnet-tool-install
