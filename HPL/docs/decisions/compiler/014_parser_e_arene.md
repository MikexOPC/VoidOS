# 014: parser a discesa ricorsiva con AST in arene

Stato: adottata per il parser del sottoinsieme concordato.
Data: 2026-10-14.

## Confronto
Il tutorial LLVM usa discesa ricorsiva e precedenze degli operatori.
Go usa un parser scritto a mano con recupero e limiti di annidamento.
Lua usa discesa ricorsiva e precedenze per le espressioni, insieme alla generazione del codice.
Per noi la generazione durante il parsing accoppierebbe fasi che devono restare separate.
La ricorsione senza limiti rischia esaurimento dello stack; un AST profondamente boxed anche al drop.
Motivi storici e rimpianti ufficiali non verificati; non ne attribuiamo.

## Decisione
Parser scritto in Rust senza dipendenze, con precedenze usuali approvate nella decisione 013.
Separare AST e parsing; conservare nodi nelle liste con indici dei figli.
Limitare profondità a 32 per default, configurabile fino a 64.
Limitare nodi ed errori; recuperare senza ripetere una posizione indefinitamente.
Non implementare semantica, interpretazione o forme ancora non concordate.
La grammatica unica viene estesa nello stesso file del lessico, senza una seconda copia.

## Conseguenze
Problema risolto: struttura sintattica verificabile e limitata su input non fidato.
Beneficiari: analisi semantica futura e autori dei programmi.
Costo: arene, indici e sincronizzazione degli errori.
Costo temporale O(n) con numero fisso di precedenze; memoria O(n) limitata.
Reversibilità: rappresentazione interna modificabile; sintassi richiede nuova decisione.
Il parser conserva il testo di nomi e tipi; non risolve simboli.

## Fonti
- [LLVM: parser](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/LangImpl02.html).
- [Go: parser](https://go.dev/src/go/parser/parser.go).
- [Lua: parser](https://www.lua.org/source/5.4/lparser.c.html).

## Confini
Benchmark e test vengono eseguiti prima della consegna.
Gli output con errori non possono essere usati come programmi validi.
