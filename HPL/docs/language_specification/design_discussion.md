# Discussione delle regole iniziali

## Scopo
Raccogliere una proposta concreta senza anticipare decisioni dell'utente.
Stato: l'utente ha chiesto di discutere alcune regole prima di approvarle.
Le regole già approvate sono in [entry_point_and_functions.md](entry_point_and_functions.md).
La bozza dell'utente è in [syntax.md](../syntax/syntax.md) e guida la discussione.
Le proposte precedenti nella tabella seguente non sostituiscono quella bozza.

## Proposta da discutere
| Area | Proposta | Motivazione progettuale |
| --- | --- | --- |
| Sintassi | Parole inglesi e parentesi graffe | Familiarità e struttura esplicita |
| Costrutti | Funzioni, variabili, condizioni, cicli | Primo sottoinsieme utile |
| Tipi | Tipizzazione statica; inizialmente i64 e bool | Limitare il lavoro iniziale |
| Mutabilità | Variabili immutabili salvo dichiarazione esplicita | Modifiche riconoscibili |
| Valutazione | Operandi valutati da sinistra a destra | Comportamento prevedibile |
| Aritmetica | Errore su overflow e divisione per zero | Nessun risultato implicito |

## Metodo di discussione
Chiedere quali aree l'utente vuole cambiare e affrontarne una alla volta.
Valutare esplicitamente sintassi, semantica, costi e possibilità di cambiare in futuro.
Confrontare almeno tre soluzioni prima di adottare una feature non banale.
Non dedurre l'approvazione di altre regole da una scelta su una sola area.

## Ricerca iniziale, non una decisione
Rust documenta precedenze e ordine di valutazione per categoria di espressione.
Go documenta proprie regole su dichiarazioni, operatori e ordine di valutazione.
Zig distingue dichiarazioni costanti e variabili e documenta l'aritmetica.
La specifica del progetto deve scegliere regole proprie senza assumere equivalenze.
Il confronto dettagliato e i casi di conformità seguiranno la discussione.

## Fonti
- [Rust: espressioni](https://doc.rust-lang.org/reference/expressions.html).
- [Go: specifica](https://go.dev/ref/spec).
- [Zig: riferimento](https://ziglang.org/documentation/master/).

## Confini
Questa bozza non definisce grammatica, parole riservate o messaggi di errore.
Ownership, riferimenti e concorrenza non sono ancora specificati; moduli in modules/overview.md.
Non contiene programmi presentati come eseguibili.
