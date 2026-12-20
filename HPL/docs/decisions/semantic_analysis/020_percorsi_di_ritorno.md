# 020: verifica dei percorsi di ritorno

Stato: regole approvate esplicitamente dall'utente il 2026-10-15.

## Confronto
Go usa istruzioni terminanti strutturali: if con else e due rami terminanti;
un for senza condizione e senza break può terminare strutturalmente il corpo.
Java definisce completamento normale e raggiungibilità, considerando condizioni costanti e break.
Rust distingue loop divergenti senza break e il tipo never dalle normali espressioni.
Le differenze dipendono da analisi strutturale, costanti riconosciute e costrutti disponibili.
HPL riconosce solo letterali bool per mantenere il controllo piccolo e prevedibile.
Non si tenta di provare condizioni aritmetiche o terminazione generale dei programmi.
Motivi storici e rimpianti non verificati; nessuna attribuzione di problemi empirici.

## Decisione approvata
Rifiutare con E0211 una funzione ordinaria con risultato che può raggiungere la fine del corpo.
If con true/false letterale seleziona il ramo; altre condizioni considerano entrambi.
Un ciclo true può completare solo mediante break raggiungibile riferito a quel ciclo.
Cicli false non eseguono il corpo; altre condizioni possono consentire uscita normale.
Return e continue interrompono il percorso successivo nel blocco.
Break termina il blocco e segnala uscita al ciclo più interno; i cicli interni consumano i loro break.
Il codice irraggiungibile non determina percorsi ma rimane sottoposto agli altri controlli.
Main e funzioni void non richiedono un return finale.

## Implementazione e costi
Visita iterativa in postordine, senza modificare AST o API pubbliche.
Per istruzione: possibilità di completamento normale e break verso il ciclo contenitore.
Un return senza valore continua a produrre E0210, senza E0211 per lo stesso percorso.
Tabella allocata solo se esistono funzioni ordinarie con risultato.
Costo O(n) tempo e memoria, limitato dal numero di nodi del parser.
Benchmark su molte funzioni: aumenti 48-100% registrati, accettati per la nuova visita obbligatoria.
Il parser invariato oscilla anch'esso; nessuna garanzia di assenza di regressioni prestazionali.
Misure e limiti: compiler/semantic_analysis/path_verification.md.
Beneficiari: autori di funzioni; complessità contenuta senza solver o nuove dipendenze.
Cambiare le condizioni riconosciute modifica l'insieme dei programmi accettati: nuova decisione.

## Fonti e confini
- [Go: istruzioni terminanti](https://go.dev/ref/spec#Terminating_statements).
- [Java: raggiungibilità](https://docs.oracle.com/javase/specs/jls/se25/html/jls-14.html#jls-14.22).
- [Rust: loop](https://doc.rust-lang.org/reference/expressions/loop-expr.html).
Non verifica tipi dei risultati, effetti delle chiamate o terminazione generale.
