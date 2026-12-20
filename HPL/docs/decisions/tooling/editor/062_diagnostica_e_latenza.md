# 062 - Diagnostica editor e completamenti senza I/O nel percorso di richiesta

## Confronto
Rust-analyzer integra diagnostica interna e cargo check al salvataggio, con costi diversi.
TypeScript separa il controllo dei tipi dall'emissione con noEmit e tooling incrementale.
HPL usa check self-hosted sui file salvati e controlli locali su testo in modifica.
La provenienza degli errori del sorgente composto richiede ancora supporto del compilatore.

## Decisione
Restituire subito i componenti locali e quelli in cache, aggiornando gli import in background.
Precaricare i documenti locali ad apertura/modifica e togliere le letture sincrone dai provider.
Default quickSuggestionsDelay di 10 ms limitato a HPL/HPLS.
Diagnostica locale per errori UI inequivocabili e check del main salvato senza build.
Workspace Trust prima di eseguire check, timeout e output massimo espliciti.
Con import, gli errori self-hosted sono segnalati come riferiti al sorgente espanso.
Le impostazioni delle estensioni AI restano sotto controllo dell'utente.
Il costo è un indice in memoria e un processo di check dopo salvataggio.
La funzionalità è rimovibile senza cambiare HPL. Nessuna dipendenza aggiunta.

## Fonti
https://rust-analyzer.github.io/book/configuration.html
https://www.typescriptlang.org/tsconfig/noEmit.html
https://code.visualstudio.com/api/references/vscode-api
