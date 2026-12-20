# 061 - Preview gestita dall'extension host

## Problema
PowerShell 7 manca sul computer dell'utente e blocca l'anteprima.

## Confronto
Slint usa tooling integrato per renderizzare i componenti durante lo sviluppo.
Qt QML Preview avvia un target e ne aggiorna i componenti, richiedendo la configurazione del target.
Il tooling VS Code per compilatori può avviare eseguibili tramite Node child_process.spawn.
Quest'ultima soluzione riusa il compilatore HPL e riduce i prerequisiti installati.
Il costo è gestire watcher, processi, riavvio e pulizia nell'estensione.
Rimpianti storici specifici non verificati.

## Decisione
Sostituisce il lancio PowerShell delle decisioni 060 e correzioni 0.3.1.
Usare Node integrato in VS Code, spawn con shell false e watcher VS Code.
Compilazioni seriali, debounce 300 ms, timeout 120 secondi e output dedicato.
Mantenere l'ultima app valida sugli errori, riavviarla dopo compilazione valida.
Stop attende la chiusura dei processi posseduti e pulisce gli output della sessione.
Il monitoraggio copre il workspace del main o la sua cartella se esterno.
La modifica riguarda gli utenti UI ed è rimovibile senza cambiare sintassi HPL.
Nessuna nuova dipendenza esterna.

## Fonti
- https://docs.slint.dev/latest/docs/slint/guide/tooling/vscode/
- https://doc.qt.io/vscodeext/vscodeext-how-preview-qml.html
- https://nodejs.org/api/child_process.html
- https://code.visualstudio.com/api/references/vscode-api
