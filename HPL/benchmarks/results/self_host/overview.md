# Misure check self-hosted

## Scopo
Registrare una baseline ripetibile per il controllo delle chiamate ordinarie.

## Funzionamento
Eseguire pwsh -NoProfile -File scripts/self_host/measure_check_calls.ps1.
Genera 100, 1000 e 5000 chiamate a una funzione con un parametro intero.
Misura tre esecuzioni check per dimensione e salva campioni e mediana in JSON.
Il report identifica eseguibile tramite SHA256 e data UTC.
Gli output transitori sono isolati in build e rimossi dopo la misura.

## Confini
Misura il tempo complessivo del processo, includendo il suo avvio.
La prima raccolta costituisce la baseline; manca un confronto con il compilatore precedente.
Non misura picco di memoria, esecuzione dei programmi o crescita del numero delle funzioni.
