# Componenti e finestre

## Scopo
Comporre alberi UI statici da file HPL importati e configurare la massimizzazione.

## Regole
UI-COMPONENT-001 definisce public component Nome { elementi } come componente esportato.
UI-COMPONENT-002 usa #use per importare file HPL secondo le regole dei moduli.
UI-COMPONENT-003 definisce Nome istanza { proprietà e figli } come Container composto.
UI-COMPONENT-004 dispone il corpo del componente prima del corpo dell'istanza nel contenitore.
UI-COMPONENT-005 risolve gli eventi nello scope HPL del punto di istanziazione.
UI-COMPONENT-006 mantiene ID e selettori espliciti e condivisi nel modello UI attuale.
UI-COMPONENT-007 rifiuta duplicati, ricorsione e superamento dei limiti di espansione.
UI-WINDOW-001 usa window(titolo, w, h) per le dimensioni iniziali.
UI-WINDOW-002 usa window(titolo, w, h -> mw, mh) per il canvas massimizzato.
UI-WINDOW-003 richiede dimensioni intere positive, massimo 4096 per asse.
UI-WINDOW-004 aggiorna rendering e coordinate del mouse durante massimizzazione e ripristino.
Sono ammesse al massimo 64 definizioni e 64 livelli di annidamento espanso.

## Esempi
public component Sidebar { Text { text: "Menu"; } }
window("App", 1000, 640 -> 1920, 1080) { Sidebar sidebar {} }
Un componente che istanzia sé stesso deve fallire durante la compilazione.

## Confini
Parametri dei componenti, proprietà reattive ed ereditarietà richiedono specifiche successive.
Il canvas massimizzato viene scalato nell'area client disponibile.
Il fullscreen senza bordi richiede una decisione distinta.
