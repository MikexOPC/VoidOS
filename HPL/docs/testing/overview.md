# Verifiche della prima implementazione

## Scopo
Verificare token, posizioni, input ostili e interfaccia del primo eseguibile.

## Funzionamento
Suite ripetibile Stage 0/Stage 2: [parità self-hosted](self_host_parity.md).
Test Rust senza dipendenze: casi normali, commenti, operatori, stringhe grezze e limiti.
Test end-to-end: la CLI legge esempi versionati e restituisce token oppure errori.
Campioni generati deterministici verificano progresso e limiti del lexer.
Benchmark autonomo Rust: sorgenti sintetici di dimensioni crescenti, build release.

## Confini
Sono aggiunti test di parsing, precedenze, recupero, limiti e CLI parse.
Verificati bool e interi in variabili, operatori, argomenti e risultati; altri tipi ancora parziali.
Verificati return ordinari con/senza valore, annidamento, intervalli e limite degli errori.
Benchmark return_throughput misura check su 100, 1000 e 5000 funzioni con return.
Verificati percorsi senza return, cicli true/false, break annidati, limiti e blocchi con 10000 dichiarazioni.
Verificati duplicati, ricorsione, arità, chiamate annidate/globali e sequenza di 10000 chiamate.
Call_throughput misura check su sorgenti con 100/1000/5000 funzioni e relative chiamate.
Verificati letterali contestuali, estremi negativi, intervalli, void come valore e cascate diagnostiche.
Verificati primo esecutore, output e limiti; backend e garanzie complete di memoria restano aperti.
Runtime: output a file di riferimento, ricorsione, scope, cicli, overflow, divisione e quote logiche.
Runtime_throughput misura run e analisi su cicli da 100/1000/10000 iterazioni.
La copertura strumentata e fuzzing con cargo-fuzz richiedono strumenti ulteriori.
La generazione deterministica non sostituisce una campagna di fuzzing con coverage.
String/getline: 34 nuovi test su API e CLI, I/O fallibile, quote, UTF-8 e prompt prima dell'input.
Input_throughput misura 100/1000/10000 righe lette e confrontate, con output verificato.
Conversioni: 23 nuovi test su arità, tipi, intervalli, inferenza, effetti singoli, limiti e CLI.
Conversion_throughput misura analisi e run su 100/1000/10000 iterazioni con conversioni annidate.
Testo numerico: 24 nuovi test, inclusa proprietà di lettura di tutti i 65536 valori i16.
Integer_text_throughput misura testo di lunghezza crescente e calcoli su input numerico ripetuto.
Input con destinazione: 36 nuovi test; quote, scrittura atomica, scope, diagnostiche e CLI.
Typed_input_throughput confronta programmi equivalenti con destinazione e forma per valore.
IR: 37 nuovi test su tipi, ID, scope, controllo, limiti, robustezza, dump e CLI senza esecuzione.
Lowering_throughput misura analisi, generazione IR e dump su 100/1000/5000 dichiarazioni.
Esecutori: 36 nuovi test, confronto di output/diagnostica/input consumato, quote e atomicità.
Moduli: 51 nuovi test su scope, grafo, percorsi, quote, diagnostiche e confronti AST/IR.
Engine_throughput misura entrambe le pipeline, inclusa compilazione, su CPU e input ripetuto.
Editor: 13 test Node, di cui 8 con il tokenizer TextMate/Oniguruma fornito da VS Code installato.
Verificati pacchetto VSIX, installazione isolata ed esempio; nessuna installazione nel profilo personale.
