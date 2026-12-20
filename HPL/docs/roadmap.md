# Roadmap

## Scopo e metodo
Portare un sottoinsieme piccolo all'esecuzione; ogni fase si chiude con docs, test, esempio e benchmark.
Si registrano anche copertura, input ostili e limiti delle verifiche.
La fase documentale iniziale non ha benchmark o programmi eseguibili applicabili.
Non iniziare una fase implementativa finché la precedente non soddisfa i criteri.

## 0. Fondazione documentale
Obiettivo: obiettivi condivisi, tecnologie e questioni ancora da concordare.
Criterio: documenti coerenti, fonti annotate e collegamenti validi.
Stato: preparata; le regole del linguaggio restano in discussione.
La base Cargo e il comando lex sono ora verificati.

## 1. Specifica minima
Obiettivo: concordare sintassi e semantica di un sottoinsieme implementabile.
Criterio: grammatica EBNF unica, regole numerate e casi di conformità definiti.
Prima del codice: ricerca su almeno tre soluzioni per ogni feature non banale.
I casi diventano esempi eseguibili verificati non appena esiste l'esecutore.
Le proposte di discussione non sono presentate come programmi funzionanti.

## 2. Lettura del sorgente e lexer
Obiettivo: produrre token e posizioni affidabili.
Criterio: test su codifica, terminatori di riga, input ostili e limiti configurabili.
Stato: primo sottoinsieme lessicale implementato, 25 test verdi e benchmark iniziale.
Stringhe grezze e #use riconosciuti; decimali futuri, escape interpretati nelle fasi successive.

## 3. Parser e AST
Obiettivo: riconoscere la grammatica approvata e recuperare dopo gli errori.
Criterio: precedenze verificate, annidamento limitato, nessun crash nei casi testati.
Stato: primo sottoinsieme implementato; AST in arene, recupero e 30 test del parser.
Suite complessiva: 57 test; benchmark del parser e confronto del lexer eseguiti.

## 4. Analisi semantica e diagnostica
Obiettivo: verificare nomi, scope e tipi con errori leggibili.
Criterio: messaggi esatti, posizioni e codici verificati; errori a cascata soppressi.
La diagnostica di base viene sviluppata anche nelle fasi precedenti.
Stato: verificati main duplicati, contesto dei cicli, nomi, scope e const.
Suite complessiva: 725 test verdi (1 test Windows sui link/junction filtrato per permessi); benchmark di analisi, esecuzione, input, conversioni, IR, moduli, buffer, struct, array e backend nativo eseguiti.
Verificate condizioni e operandi logici di tipo noto. Controllo dei tipi ancora parziale.
Verificate forma e percorsi dei return ordinari; compatibilità bool e interi implementata.
Verificati nomi, arità, tipi e conversioni intere; altri tipi e conversioni decimali ancora da completare.

## 5. Interprete dell'AST
Obiettivo: prima esecuzione completa della semantica approvata.
Criterio: esempi verificati, errori di esecuzione e limiti delle risorse testati.
Stato: primo programma con print, funzioni e cicli eseguito e verificato.
Nucleo bool, interi e string, getline, prompt e conversioni intere; conversioni decimali ancora future.
Parse_int e parse_<tipo> permettono il primo programma che calcola su input numerico.
Getline(&let nome) legge in string e interi con aggiornamento solo dopo input valido.
Moduli locali: #use, funzioni public e globali privati verificati con entrambi gli esecutori.

## 6. IR e backend nativo
Obiettivo: tradurre in codice nativo dopo una decisione sul backend.
Criterio: contratti IR documentati, confronto con l'interprete e target verificato.
Disponibili IR strutturata (`ir`, `run-ir`), CFG verificata con analisi di disponibilità/prestiti, e backend nativo LLVM (`hplc build`, decisione 046) via `clang -O2`.
Copertura attuale end-to-end fino a `.exe` nativo: `bool`, interi `i8..u64`, `float`, `double`, `char`, `string` con RC, operatori bitwise/shift/modulo, `enum` + `when` esaustivo (050), `struct`, array fissi (045), `buffer` (042), `list<T>` (052), stdlib v0.1 (`str_*`, `arg_*`, `file_*`, `sys_exec`, 051) e UI dichiarativa Win32 + `.hpls` (049).
Compilatore self-hosted con fixed-point Stage 3 e suite di parità; stato e limiti in compiler/self_host/calls_and_conditions.md, criteri di passaggio nella decisione 056.

## 7. Ottimizzazione
Obiettivo: migliorare prestazioni misurate conservando la semantica.
Criterio: benchmark prima/dopo e test differenziali con ottimizzazioni disattivate.

## 8. Risorse e librerie
Obiettivo: estendere tipi e gestione delle risorse con garanzie documentate.
Organizzare le librerie per requisiti: base senza OS, allocazioni, servizi di piattaforma.
Criterio: decisioni su memoria ed errori; test delle garanzie e delle API.
Base 037: stringhe condivise; nuovi tipi posseduti solo insieme ai controlli, dopo CFG e analisi.

## 9. Strumenti e ambienti
Installazione locale hplc tramite Cargo nel PATH esistente, senza installer dedicato.
Disponibile estensione VS Code privata di base, senza analyzer o suggerimenti personalizzati.
Obiettivo: strumenti di sviluppo e supporto graduale a OS, desktop e web.
Criterio: prima prova freestanding e piccole applicazioni riproducibili per ogni target.
Separare supporto del linguaggio, librerie di piattaforma e progetto del kernel.
Web, GUI e desktop saranno librerie sopra il linguaggio di base a basso livello.

## Confini
Nessuna data di consegna o parità con Rust è promessa.
Una VM, il supporto ASM inline e l'auto-compilazione richiedono motivazioni proprie.
