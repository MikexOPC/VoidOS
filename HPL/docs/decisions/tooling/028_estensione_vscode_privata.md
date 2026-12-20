# 028: estensione VS Code privata di base

## Contesto
2026-10-15: richiesta dell'utente di creare extension con icona e colori.
Analyzer e suggerimenti personalizzati sono una tappa separata.
Problema: riconoscere e leggere comodamente i programmi HPL già eseguibili.

## Soluzioni studiate
Esaminate le estensioni integrate C++, Rust e Go di VS Code 1.140.0 installato.
Tutte registrano language ID, grammatica TextMate e configurazione separata dell'editor.
C++ distingue C/C++ e grammatiche aggiuntive: copre più contesti, ma aumenta le regole.
Rust mantiene una grammatica ricca di scope; il progetto HPL non ha bisogno della sua complessità.
Go configura commenti, parentesi e indentazione insieme alla grammatica del linguaggio.
Le configurazioni esplicite coprono casi particolari, ma vanno mantenute allineate alla sintassi.
Le grammatiche colorano forme lessicali; non risolvono simboli o tipi come un analyzer.
Le motivazioni storiche e i rimpianti degli autori non sono documentati: non vengono attribuiti.
Nessun codice copiato dalle grammatiche esistenti; studiata solo la separazione delle responsabilità.

## Decisione
Estensione dichiarativa privata, con file JSON originali e icona derivata dal logo fornito.
Colori tramite scope standard, compatibili con i temi esistenti; nessun tema globale imposto.
Icona tramite contributes.languages.icon, soggetta alle regole del tema di file attivo.
Configurazione limitata a commenti // e /* */, graffe, parentesi, virgolette e indentazione.
Nessun supporto che presenti &let, classi o import come funzionalità già implementate.
Pacchetto VSIX locale generato con ZIP di .NET, senza scaricare vsce o altre dipendenze.
Nessuna nuova dipendenza di produzione o componente con codice attivo nell'estensione.
Tooling di verifica usa gli strumenti già installati; limiti dei controlli documentati.
Il futuro analyzer userà hpl e non dovrà duplicare registrazione e grammatica.

## Costi e confini
Manutenzione di regole lessicali e configurazione; nessuna modifica a compilatore o runtime.
Reversibile disinstallando l'estensione; nessuna modifica alla semantica HPL.
Nessun processo automatico, accesso a rete, installer globale o pubblicazione.
Colorare un nome non prova che sia definito o che abbia un tipo valido.

## Fonti primarie
- https://code.visualstudio.com/api/language-extensions/syntax-highlight-guide
- https://code.visualstudio.com/api/language-extensions/language-configuration-guide
- https://code.visualstudio.com/api/extension-guides/file-icon-theme
- https://code.visualstudio.com/api/working-with-extensions/publishing-extension
- https://github.com/microsoft/vscode/tree/main/extensions/cpp
- https://github.com/microsoft/vscode/tree/main/extensions/rust
- https://github.com/microsoft/vscode/tree/main/extensions/go
Esame locale: D:/VsCode/07f806f999/resources/app/extensions/{cpp,rust,go}.
