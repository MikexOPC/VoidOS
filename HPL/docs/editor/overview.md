# Integrazione con gli editor

## Scopo
Supportare HPL/HPLS, diagnostica dei buffer e anteprima UI in VS Code.

## Funzionamento
L'estensione include grammatiche TextMate, completamenti, snippet, hover e Color Picker.
I provider di completamento restituiscono risultati sincroni da indici e cache in memoria.
Il default quickSuggestionsDelay è zero per HPL/HPLS.
I nuovi import vengono indicizzati in background.
Il tema selezionabile HPL Midnight copre editor, pannelli, popup, liste e stato.
Le diagnostiche locali vengono calcolate a ogni modifica.
Dopo 150 ms di pausa si avvia anche il check completo dei buffer correnti.
I sorgenti e gli import raggiungibili vengono copiati in una directory temporanea.
I buffer aperti HPL e HPLS sostituiscono il contenuto su disco nella copia.
Il compilatore verifica la copia, mantenendo i documenti originali senza salvataggio.
Nuove modifiche invalidano e cancellano i check precedenti.
Le copie temporanee vengono eliminate alla conclusione anche in caso di errore.
Preview Live compila ed esegue l'app tramite Node, con watcher e debounce di 300 ms.
La preview usa i sorgenti salvati e riparte con stato iniziale a ogni build valida.
Stop Preview termina i processi posseduti e pulisce gli output della sessione.

## Confini
Il check richiede workspace attendibile, URI locali e toolchain HPL individuabile.
Il check mostra gli errori che il compilatore corrente è in grado di rilevare.
Gli errori dopo espansione import/UI mantengono le coordinate del sorgente composto sul main.
La durata del feedback completo comprende debounce, copia e tempo di esecuzione del check.
Le preferenze esplicite dell'utente possono cambiare il ritardo dei suggerimenti.
Le estensioni AI gestiscono autonomamente i propri suggerimenti inline.
Il tema si seleziona da Preferences: Color Theme.
Uso e installazione in extension/README.md, verifiche in verification_report.md.
Decisioni di riferimento 061, editor/062 ed editor/063 nell'area tooling.

## Correzione 0.6.1
La copia temporanea e l'indice dei suggerimenti riconoscono anche #use senza punto e virgola.
Il compilatore self-hosted accetta già questi import.
La mancata copia generava E1402 spurio sulle istanze di componenti validi.
