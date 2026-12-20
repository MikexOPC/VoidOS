# 063 - Controllo dei buffer e tema editor

## Problema
Il check su disco ignora il testo ancora non salvato e rinvia gli errori.

## Ricerca
TypeScript usa snapshot dei documenti per analisi incrementale e servizi sincroni.
Rust-analyzer distingue analisi interna dai controlli cargo che leggono file salvati.
Gopls aggiorna gli errori locali dopo modifiche e ritarda le analisi più costose.
Servizi incrementali dedicati riducono la latenza, con costo di manutenzione maggiore.
Rimpianti storici specifici non verificati nelle fonti consultate.

## Decisione
Per HPL usare il check esistente su copie temporanee dei sorgenti e import raggiungibili.
Sovrapporre tutti i buffer aperti, senza salvare i documenti dell'utente.
Eseguire dopo 150 ms di pausa e scartare risultati di revisioni precedenti.
Cancellare processi superati, eliminare le copie dopo ogni check.
Offrire tutti gli errori emessi dal check corrente, mantenendone i limiti semantici.
Gli errori dopo espansione restano riferiti al sorgente composto sul main.
Il costo è scrittura temporanea e avvio del processo; un LSP incrementale resta evoluzione.
Per i suggerimenti usare risultati sincroni e default quickSuggestionsDelay a zero.
Rifinire HPL Midnight su pannelli, liste, suggerimenti, errori e selezioni.
Il tema rimane selezionabile dalle preferenze dell'utente.
La modifica è rimovibile e non cambia la sintassi. Nessuna nuova dipendenza.

## Fonti
https://github.com/microsoft/TypeScript/wiki/Using-the-Language-Service-API
https://rust-analyzer.github.io/book/configuration.html
https://go.googlesource.com/tools/+/show/master/gopls/doc/settings.md
https://code.visualstudio.com/api/references/vscode-api
