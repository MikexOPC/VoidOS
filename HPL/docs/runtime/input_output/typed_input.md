# Input con destinazione modificabile

## Scopo
Implementare getline(&let nome), approvato nella decisione 029.
Esempio completo: examples/runtime/typed_input/double_program.hpl.

## Flusso
Il lexer distingue & da &&; il parser crea un nodo argomento MutableAccess(nome).
Il nodo contiene nome e intervallo, senza introdurre valori riferimento nel linguaggio.
Il resolver controlla scope, modificabilità, tipo e contesto della chiamata.
String e tutti i tipi interi sono ammessi; getline con destinazione ha tipo void.
Gli argomenti MutableAccess non vengono valutati come copie del valore corrente.
Il runtime verifica lo spazio per il risultato void prima di leggere o scrivere.
La destinazione viene cercata una volta nei locali del frame corrente, poi nei globali.
Un riferimento Rust esclusivo al binding resta valido per la lettura e la sostituzione.
Non si esegue codice HPL, non si cambiano scope e non si espone quel riferimento all'host.
Il canale restituisce testo UTF-8; TextBudget ricontrolla la quota anche per canali iniettati.
Il testo temporaneo conta nella quota viva anche per una destinazione intera.
Il parsing numerico riusa parse_integer_text con formato prima dell'intervallo.
Solo il valore completamente costruito sostituisce il precedente; nessun troncamento.
Il testo precedente e quello nuovo possono coesistere e devono rientrare nella quota.
Il risultato void viene aggiunto allo stack nello spazio già verificato, senza fallimenti logici.
Getline() conserva il comportamento e restituisce string usando lo stesso InputRequest.
InputRequest centralizza lettura e quote in runtime/input_output/input_request.rs per AST e IR.

## Costi e limiti
Ricerca nella gerarchia: O(somma dei logaritmi delle dimensioni degli scope visitati), BTreeMap.
Lettura e parsing O(byte della riga), con memoria temporanea limitata dalle quote.
Nessuna scansione delle funzioni o dell'intero AST durante la lettura.
Input/errori possono consumare byte; non esiste rollback dello stream né recupero dell'errore.
I canali personalizzati dell'host rimangono responsabili del rispetto del contratto di lettura.
Non si implementano riferimenti generali, puntatori raw, durate annotate o concorrenza.
Non vengono offerte garanzie sull'allocatore del processo o su errori fatali dell'host.

## Verifiche
Test di conformità, sicurezza e misure: [rapporto](typed_input_verification.md).
