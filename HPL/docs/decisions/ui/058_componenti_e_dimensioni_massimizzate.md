# 058 - Componenti UI e dimensioni massimizzate

## Scopo
Comporre sidebar e chat da file HPL separati e configurare la UI massimizzata.
Sintassi approvata dall'utente nella conversazione corrente.

## Confronto
- Slint dichiara componenti esportabili e li usa come elementi dell'albero.
  Proprietà e binding richiedono un contratto dedicato tra istanze e applicazione.
- QML offre componenti in file separati e interfacce tramite proprietà e segnali.
  Il caricamento e la risoluzione dei tipi aggiungono responsabilità al runtime.
- Flutter compone widget; stato e notifiche attraversano esplicitamente l'albero.
  La ricostruzione delle descrizioni richiede un motore di aggiornamento dedicato.
Rimpianti storici specifici non verificati nelle fonti consultate.

## Decisione
Usare public component Nome { ... } e Nome istanza { ... } con import #use ordinari.
Il componente è un albero dichiarativo espanso staticamente in un Container istanza.
Il corpo dell'istanza aggiunge proprietà e figli al contenitore del componente.
Stili e animazioni conservano gli ID espliciti del modello attuale.
Gli eventi seguono lo scope HPL del punto di istanziazione.
Le definizioni devono precedere l'espansione, anche quando importate.
Rifiutare definizioni duplicate ed espansioni ricorsive o oltre i limiti.
Limitare a 64 definizioni e 64 livelli; il self-hosted limita l'espansione a 1 MiB.
Parametri, binding ed ereditarietà richiedono decisioni proprie.

## Finestra
window("App", w, h -> mw, mh) definisce dimensioni iniziali e canvas massimizzato.
La massimizzazione usa il pulsante Windows e conserva la barra del titolo.
Il canvas logico massimizzato viene adattato all'area client reale.
Anche le coordinate del mouse vengono trasformate nello spazio logico del canvas.
Il ripristino torna al canvas corrispondente all'area client della finestra normale.
Dimensioni consentite da 1 a 4096 per asse, come il limite attuale del framebuffer.
La forma a tre argomenti segue l'area client durante il resize.

## Costi e confini
L'espansione statica aumenta il sorgente; valgono limiti di byte e profondità.
La scalatura del canvas ha un costo per frame, da misurare e verificare visivamente.
I componenti sono alberi dichiarativi; stato e proprietà reattive richiedono decisioni proprie.
La build nativa richiede clang e il runtime C del progetto.

## Fonti
- https://docs.slint.dev/latest/docs/slint/guide/language/coding/file/
- https://doc.qt.io/qt-6/qml-qtqml-component.html
- https://docs.flutter.dev/resources/architectural-overview
