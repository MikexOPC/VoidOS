# HPL & HPLS Language Support

Estensione privata per Visual Studio Code, versione 0.6.1.

## Scrittura e tema
Supporto HPL/HPLS, grammatiche, snippet, hover e Color Picker.
Completamenti di tipi, keyword, proprietà UI, animazioni e componenti importati.
I suggerimenti vengono restituiti dalla memoria e il ritardo predefinito è zero.
I nuovi import si aggiornano in background.
Preferences → Color Theme → HPL Midnight attiva il tema aggiornato.
Il tema coordina editor, sidebar, pannelli, popup dei suggerimenti e barra di stato.

## Errori durante la scrittura
Le diagnostiche compaiono nel pannello Problemi e nell'editor.
I controlli UI locali vengono eseguiti a ogni modifica.
Dopo 150 ms di pausa viene eseguito il check sui buffer non salvati.
La copia temporanea include main, moduli e HPLS raggiungibili dagli import.
I documenti originali restano senza salvataggio e le copie vengono eliminate dopo il check.
Il risultato precedente viene sostituito soltanto da un risultato della revisione corrente.
Serve un workspace attendibile con file locali e toolchain HPL configurata o rilevabile.
Gli errori disponibili seguono i controlli implementati dal compilatore self-hosted.
Le posizioni successive all'espansione degli import sono indicate sul main come sorgente espanso.

## Preview Live
Premi Preview Live nella barra dell'editor per avviare l'applicazione nativa.
L'estensione salva i documenti per la preview e avvia il compilatore tramite Node integrato.
A ogni salvataggio HPL/HPLS ricompila e riapre la finestra, con stato iniziale.
Gli errori di build lasciano aperta l'ultima versione valida.
Stop Preview interrompe il monitoraggio, termina i processi e pulisce gli output.
Il comando è abilitato durante una sessione attiva.
I messaggi compaiono in Output → HPL Preview.

## Toolchain e ingresso
Servono Windows, clang nel PATH di VS Code e una toolchain HPL compilata.
La toolchain contiene build/hplc_self.exe e i runtime in self_host/.
Imposta hpl.toolchainPath o HPL_HOME, oppure seleziona la cartella all'avvio della preview.
Il punto di ingresso viene cercato nei sorgenti HPL del workspace.
Con più applicazioni imposta hpl.preview.entry al main desiderato.
I componenti importati si dichiarano con public component e vengono composti dal main.

## Installazione
Extensions → menu … → Install from VSIX… → dist/hpl-language-0.6.1.vsix.
Esegui Developer: Reload Window dopo l'aggiornamento.
Ctrl+Spazio richiama manualmente i suggerimenti.
Le impostazioni esplicite dell'utente possono cambiare i default HPL/HPLS.
Le estensioni AI gestiscono separatamente i propri suggerimenti inline.

## Sviluppo
npm test esegue test unitari e test della diagnostica sui buffer.
Per il motore reale imposta HPL_VSCODE_ASAR al node_modules.asar di VS Code.
node --test tests/host/*.test.cjs include le prove native della preview.
tools/package_extension.ps1 rigenera il VSIX durante lo sviluppo.
La colorazione e i completamenti restano sintattici; un LSP incrementale è un'evoluzione futura.
