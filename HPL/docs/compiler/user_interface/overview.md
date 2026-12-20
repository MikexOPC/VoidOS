# Componenti e anteprima UI

## Scopo
Comporre una finestra da componenti HPL e verificarla durante lo sviluppo.
Sintassi e limiti sono nella specifica user_interface e nelle decisioni 058/059.

## Uso
Dalla radice del repository puoi avviare l'anteprima con questo comando.

```powershell
pwsh -NoProfile -File scripts/ui/preview.ps1 -Source examples/ui/composition/main.hpl
```

Source accetta anche il percorso assoluto di un main.hpl in un'altra cartella.
Il compilatore viene eseguito dalla radice HPL per trovare i runtime C.
L'applicazione viene eseguita dalla cartella del proprio main.hpl.
Gli import sidebar.hpl e chat.hpl definiscono public component Sidebar e Chat.
Main istanzia Sidebar sidebar {} e Chat chat {} dentro un contenitore di layout.
Gli ID degli elementi e i selettori HPLS seguono il modello UI esistente.
Gli eventi dei componenti possono aggiornare variabili dello scope di istanziazione.
L'esempio invia messaggi e azzera il contatore tramite due componenti diversi.

## Massimizzazione
La forma window("App", 1000, 640 -> 1920, 1080) configura il canvas massimizzato.
Il runtime Win32 scala il canvas nell'area client e converte le coordinate del mouse.
Il ripristino ritorna alle dimensioni client normali.
Dimensioni consentite da 1 a 4096 per asse; i valori runtime vengono controllati.
Stage 0 legge dimensioni letterali; il self-hosted conserva il supporto alle espressioni intere.

## Anteprima
Il salvataggio di un file HPL o HPLS attiva una nuova build dopo stabilizzazione.
Una build valida riapre la finestra con stato iniziale; una build errata mostra gli errori.
La versione valida precedente rimane disponibile durante gli errori di compilazione.
Q termina con chiusura dell'app e pulizia dei file generati.
Ctrl+C è gestito come richiesta di chiusura nei terminali interattivi supportati.
La directory di anteprima è univoca e contiene solo gli output di questa esecuzione.

## Confini
Gli ID sono espliciti e condivisi nel modello attuale; scegliere nomi distinti nei componenti.
Parametri dei componenti e proprietà reattive richiedono specifiche successive.
Il self-hosted mantiene i limiti attuali del caricamento degli import.
Le posizioni successive all'espansione possono riferirsi al sorgente composto.
L'anteprima ricompila ed esegue l'applicazione; considerare gli effetti del suo main.
Un arresto forzato del processo host può lasciare la directory temporanea.
