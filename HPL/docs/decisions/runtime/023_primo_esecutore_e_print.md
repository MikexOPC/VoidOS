# 023: primo esecutore e print

Stato: regole approvate esplicitamente dall'utente il 2026-10-15.

## Confronto
Lua compila in istruzioni per una VM e offre hook a conteggio di istruzioni.
La JVM rappresenta le chiamate con frame e stack di operandi separati.
Python documenta rischi di esaurimento di stack/memoria anche nella valutazione di AST limitati.
HPL usa l'AST esistente e stack espliciti, evitando ricorsione dell'host e nuove dipendenze.
Non introduce un bytecode: le azioni sono dettagli dell'interprete, non un formato del linguaggio.
Per output: C printf usa segnaposto e tipi dei parametri; errori possono causare comportamento indefinito.
Rust fmt verifica formati letterali e argomenti; Python % controlla la formattazione a runtime.
HPL mantiene la sintassi concordata e verifica formati e argomenti prima dell'esecuzione.
Non attribuiamo rimpianti storici; i compromessi descritti sono valutazioni del progetto.

## Decisione approvata
Run verifica prima il sorgente, poi esegue main, interi, bool, funzioni e cicli supportati.
Print restituisce void; formato letterale obbligatorio, %d per i16/i64, %s per testo letterale.
%% stampa %, argomenti in numero esatto; nessuna nuova riga automatica.
Escape ammessi: \n, \" e \\; gli altri producono errore.
Limiti configurabili di azioni, chiamate, valori, binding, azioni pendenti e byte di output.
Getline e le stringhe generali seguono con regole dedicate sulla fine dell'input.

## Implementazione e confini
Nuova API analyze_source conserva AST e tipi; check_source resta compatibile.
La libreria di formato dipende solo dalla diagnostica; analisi e runtime la usano senza cicli.
Diagnostiche divise internamente per categoria, senza cambiare i percorsi pubblici esistenti.
L'output è raccolto in memoria con limite e poi scritto dalla CLI, anche in caso di errore runtime.
Run rifiuta i costrutti non ancora eseguibili prima di iniziare il programma.
Main senza return restituisce 0; risultati diversi da 0 non supportati da questa prima versione.
Contatori limitano risorse logiche, non misurano esattamente l'allocatore o il tempo di parete.
Nessun accesso del programma a file/rete/processi, nessun unsafe o dipendenza esterna.
Beneficiari: primo programma HPL verificabile end-to-end; costo di uno scheduler e dei limiti.
Regole nuove richiedono decisioni successive; l'interprete non sostituisce il backend nativo futuro.
Benchmark semantici oltre 10% registrati e accettati per la verifica obbligatoria dei formati.
Misure variabili anche sul parser invariato; risultati in runtime/verification_report.md.

## Fonti
- [Lua: hook](https://www.lua.org/manual/5.4/manual.html#lua_sethook).
- [JVM: frame](https://docs.oracle.com/javase/specs/jvms/se25/html/jvms-2.html#jvms-2.6).
- [Python: AST](https://docs.python.org/3/library/ast.html#ast.literal_eval).
- [C: printf](https://pubs.opengroup.org/onlinepubs/9799919799/functions/fprintf.html).
- [Rust: fmt](https://doc.rust-lang.org/std/fmt/).
- [Python: formato %](https://docs.python.org/3/library/stdtypes.html#printf-style-string-formatting).
