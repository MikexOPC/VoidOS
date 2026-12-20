# 059 - Anteprima con ricompilazione

## Scopo
Aggiornare la finestra durante lo sviluppo salvando sorgenti HPL e stili HPLS.
L'utente ha approvato ricompilazione e riapertura, con stato iniziale a ogni aggiornamento.

## Confronto
- Slint usa un interprete per ricaricare componenti e conservare proprietà e callback.
  Richiede un percorso di esecuzione dedicato allo sviluppo e compatibilità delle API.
- Qt qmlpreview osserva file QML/JavaScript e aggiorna l'applicazione tramite tooling.
  Richiede il collegamento al servizio di anteprima e alla rappresentazione QML.
- Flutter distingue ricaricamento con stato conservato e riavvio con stato iniziale.
  Le modifiche al codice nativo possono richiedere ricompilazione e riavvio completi.
Rimpianti storici specifici non verificati nelle fonti consultate.

## Decisione
Usare scripts/ui/preview.ps1 con PowerShell 7 e il compilatore self-hosted.
Osservare ricorsivamente i file .hpl/.hpls nella cartella del sorgente principale.
Calcolare snapshot SHA256 e attendere stabilità prima della compilazione.
Compilare in una directory univoca con eseguibili versionati, evitando file bloccati.
Una build fallita mostra diagnostiche e mantiene il processo dell'anteprima precedente.
Una build valida avvia la nuova versione dalla cartella del progetto e chiude la precedente.
Rimuovere gli output delle generazioni precedenti e quelli dei tentativi falliti.
Q o Ctrl+C terminano il ciclo; la pulizia è confinata alla directory di questa anteprima.
Il compilatore ha un timeout; lettura stdout/stderr asincrona evita blocchi sulle pipe.

## Costi e confini
La latenza include osservazione, compilazione, chiusura e avvio del processo.
Lo snapshot legge i sorgenti del progetto ogni mezzo secondo.
Ogni aggiornamento riparte da main e dallo stato iniziale dell'applicazione.
L'anteprima esegue il codice dell'app, con i suoi effetti su file e processi.
La conservazione dello stato durante la ricarica richiede una decisione futura.
Lo strumento richiede PowerShell 7 e il compilatore HPL self-hosted.

## Fonti
- https://docs.slint.dev/latest/docs/slint/guide/tooling/live-preview/
- https://doc.qt.io/qt-6/qtqml-tooling-qmlpreview.html
- https://docs.flutter.dev/tools/hot-reload
