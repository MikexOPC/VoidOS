# 060 - Preview e colori nell'estensione

## Scopo
Avviare l'anteprima HPL dall'editor e rendere leggibili HPL, componenti UI e stili HPLS.

## Confronto
- Slint integra preview, completamento e diagnostica nel proprio tooling dell'editor.
  La preview richiede un motore UI capace di caricare la rappresentazione dei componenti.
- Qt offre comandi nella barra dell'editor e selezione del target per QML Preview.
  La configurazione del target aggiunge un passaggio quando esistono più applicazioni.
- VS Code offre menu editor/title, terminali con argomenti strutturati e Workspace Trust.
  L'estensione deve separare lettura del sorgente ed esecuzione dei processi.
Rimpianti storici specifici non verificati nelle fonti consultate.

## Decisione
Aggiungere HPL Preview nella barra di HPL/HPLS e nella palette, più Stop Preview.
Usare scripts/ui/preview.ps1 della toolchain, con terminale PowerShell 7 dedicato.
Individuare il main dal documento, dalla configurazione o dai main.hpl del workspace.
Se esistono più candidati, far scegliere il file da una lista.
Risolvere la toolchain tramite configurazione, HPL_HOME o cartelle antenate note.
Quando manca, chiedere la cartella contenente il compilatore e lo script.
Avviare il terminale con shellArgs strutturati e URI file in workspace attendibili.
Riutilizzare l'anteprima con ricompilazione e riavvio approvata nella 059.
Aggiornare scope TextMate per componenti e ID, correggendo il conflitto colori/selettori HPLS.
Fornire HPL Midnight come tema selezionabile e snippet per componenti e finestre.

## Costi e confini
La colorazione segue gli scope del tema scelto dall'utente.
La preview richiede toolchain HPL e PowerShell 7 disponibili sulla macchina.
L'esecuzione rimane una scelta esplicita tramite comando o pulsante.
L'analisi semantica completa richiede un language server dedicato.

## Fonti
- https://docs.slint.dev/latest/docs/slint/guide/tooling/vscode/
- https://doc.qt.io/vscodeext/vscodeext-how-preview-qml.html
- https://code.visualstudio.com/api/references/contribution-points
- https://code.visualstudio.com/docs/editing/workspaces/workspace-trust
