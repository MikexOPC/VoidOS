# Primo interprete dell'AST

## Scopo
Eseguire il nucleo HPL già verificato, con output reale e limiti espliciti.

## Stringhe e negazione logica

run e run-ir condividono str_len, str_byte_at, str_slice, str_concat e int_to_str.
Gli indici sono in byte e gli estremi delle slice devono rispettare UTF-8.
La negazione logica valuta una sola volta l'operando booleano.

## Funzionamento
Stringhe e input: regole in language_specification/variables/strings_and_input.md.
Execute_source_with_io aggiunge un canale iniettato; execute_source usa input vuoto e output raccolto.
Il canale scrive l'output durante run, prima di attendere getline; il report conserva lo stesso testo.
Il testo è immutabile e condiviso con conteggio dei riferimenti, senza cicli.
Execute_source richiama analyze_source: errori statici impediscono ogni esecuzione.
Una verifica di supporto rifiuta tipi e chiamate non implementati e richiede un main.
Azioni, valori, frame e scope sono conservati in stack espliciti; niente ricorsione dell'host.
Ogni frame vede i propri locali e i globali, mai i locali del chiamante.
Return ripristina gli stack del chiamante; break/continue ripristinano lo scope del ciclo corretto.
Aritmetica controllata nel tipo intero dell'espressione (u8, i16, i32, u32, i64, u64), divisione intera verso zero e cortocircuito bool.
Conversioni tra tipi interi controllate dopo una sola valutazione dell'argomento, senza nuove azioni.
Parse_int e parse_<tipo> usano il testo immutabile senza copiarlo, con formato e intervallo distinti.
Getline(&let nome) individua un binding, legge e valida prima di sostituirne il valore.
Print usa piani di formato verificati; output raccolto e inviato al canale entro un limite in byte.
La CLI run scrive output e diagnostica e restituisce successo solo senza errori.
Run-ir esegue l'IR con gli stessi primitivi di I/O e quote: [contratto](ir_execution/overview.md).
L'esecutore del grafo è solo API Rust, per confronti: [contratto](flow_execution/overview.md).
I moduli usano globali distinti e quote condivise: ../compiler/modules/overview.md.

## Limiti predefiniti
1000000 azioni; 128 chiamate attive; 100000 binding, valori e azioni pendenti; output 1 MiB.
RuntimeLimits permette di cambiare questi limiti tramite l'API Rust.
Riga di input 16 KiB con terminatore; testo vivo 1 MiB, allocazioni condivise contate una volta.
Buffer vivi 1 MiB (maximum_buffer_bytes), contati una volta anche se prestati; solo run-ir e l'esecutore del grafo li eseguono.
I limiti sono contatori di risorse logiche, non quote esatte dell'allocatore o millisecondi.
Restano attivi i limiti di lettore e parser; zero come limite consente zero risorse della categoria.

## Confini
Bool, interi e string, funzioni, scope, cicli, print e getline; %s accetta espressioni string.
Conversioni in virgola mobile e chiamate esplicite a main non sono eseguibili.
Input bloccante senza timeout; EOF è un errore distinto dalla riga vuota.
Nessuna generazione nativa, accesso a file/rete/processi o garanzia di prestazioni da backend.
Main restituisce 0-255 come exit code; altri valori producono E0409 (decisione 034).
Output già prodotto resta disponibile se avviene un errore di esecuzione.
Stringhe e input: [dettagli e verifiche](input_output/overview.md).
