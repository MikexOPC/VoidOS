# Questioni aperte

## Scopo e gestione
Registrare le incertezze che impediscono di considerare il progetto completo.
Ogni punto viene risolto con una specifica o una decisione verificabile.
Questo documento non sostituisce la specifica e non autorizza scelte implicite.

## Regole del linguaggio
Self-hosted: parità numerica, globali e posizioni originali degli import ancora parziali.
Return self-hosted: percorsi senza risultato ancora aperti; gli if costanti sono verificati nella 057.
Chiamate self-hosted: builtin, costruttori, duplicati e mutabilità dei prestiti ancora parziali (055).
Dettagli e prosecuzione in compiler/self_host/overview.md e decisione typing/053.
Il nucleo 0.1 ha regole approvate; le estensioni di ownership richiedono ancora specifiche proprie.
Sono fissate regole su tipi, mutabilità, ordine di valutazione e divisione intera.
Lexer, parser, analisi ed esecutori implementano il nucleo approvato, senza backend nativo.
Sono approvati main con successo implicito 0, function e parametri con tipo prima del nome.
Sono approvati tipi fissi, let per riassegnare, const e conversioni numeriche esplicite.
Scope e percorsi approvati; parsing decimale intero verificato, altri formati numerici ancora futuri.

## Tipi interi e primitivi
Mancano i128/u128 e i tipi dipendenti dalla piattaforma (usize/isize). `i8`, `u16`, `float`, `double` e `char` sono implementati ed eseguibili su `run-ir`, CFG e backend nativo LLVM (decisione 047).
Il CSV degli interi riporta fino a +8,5% delle mediane; misure variabili, non ripetute qui (039).
Base memoria 037: stringhe condivise; CFG/analisi prima di nuovi tipi posseduti con i loro controlli.

## Ambiente
Rust e Cargo 1.98.1 e Git rispondono al controllo di versione.
Rust e Cargo mostrano avvisi sulla canonicalizzazione dei percorsi.
La causa degli avvisi non è verificata; build e linker funzionano con Cargo fuori sandbox.
Nel sandbox Cargo ha restituito Accesso negato; le verifiche hanno richiesto esecuzione autorizzata.
Nessuna dipendenza è stata installata o aggiunta.

## Garanzie e istruzioni da precisare
Assenza di comportamento indefinito e operazioni unsafe richiedono un contratto comune.
Definire obblighi, errori rilevabili e confini hardware prima di introdurre unsafe.
I limiti del runtime per applicazioni e kernel richiedono meccanismi diversi.
Non è dimostrabile con soli test che qualunque input non causi mai un crash.
I test, il fuzzing e i limiti riducono il rischio; i rapporti devono indicarne la portata.
Una complessità massima universale per ogni futura feature non è ancora dimostrata.
Ogni algoritmo deve dichiarare il proprio costo e i limiti applicabili.

## Stato delle verifiche
L'eseguibile legge file, analizza, mostra l'IR, compila nativamente (`hplc build`) o esegue con AST/IR; 725 test passano (1 test Windows su mklink /J filtrato).
Benchmark iniziale del parser e confronto del lexer salvati.
Primo runtime verificato; copertura strumentata e generazione nativa non verificate.
Backend futuro; base della memoria fissata nella 037; buffer (042), struct (044) e array (045) implementati in run-ir e grafo.
L'IR ha un esecutore e confronti differenziali sul nucleo; CFG/SSA e prova generale restano futuri.
Decimali non implementati; #use riconosciuto e stringhe decodificate nelle fasi successive al lexer.
La grammatica EBNF copre lessico e sottoinsieme sintattico implementato.
Check verifica unicità di int main e contesto delle uscite dai cicli.
Verificati scope delle variabili, duplicati, riferimenti e modifiche a const.
Verificati bool/interi/string e import locali; restano decimali, altri tipi e warning sui valori inutilizzati.
Nomi e arità delle chiamate ordinarie e print verificati; conversioni decimali e chiamate a main restano differite.
Collisioni tra nomi di variabili e funzioni non ancora specificate né certificate.
Percorsi return verificati con condizioni letterali; condizioni complesse non calcolate staticamente.
Verificata forma dei return nelle funzioni ordinarie; return nudo di main non specificato.
Verificati inizializzatori, let, operatori, argomenti e risultati nel nucleo bool e interi.
Gli altri tipi sono differiti; check può accettare espressioni ancora non certificate.
Intervalli dei letterali, overflow di operazioni e divisione per zero verificati nel primo esecutore.
Run rifiuta tipi non supportati prima dell'esecuzione; il risultato di main (0-255) è il codice di uscita.
Il codice 1 di main è indistinguibile dal codice 1 degli errori dello strumento.
Print supporta %d, %s string e %%; string e getline implementati con quote.
Output raccolto e scritto con limite; prompt/input interattivi implementati.
Il successo di check non certifica ancora l'intera semantica di HPL.
Il parser può produrre un AST parziale con diagnostica: non è un programma valido.
Int, u8, i16, i32, u32, i64 e u64 risolti; float, double e char non sono ancora eseguibili.
Parti facoltative del for e classi non implementate; moduli locali disponibili senza pacchetti.
Simulati guasti del canale di lettura/scrittura; errori dopo l'apertura del sorgente non simulati.
Getline è bloccante, senza timeout; EOF non è ancora gestibile dal programma.
Parsing numerico implementato; campioni runtime variabili fino a +62,4%, causa non isolata.
Input con destinazione: benchmark e limiti in runtime/input_output/typed_input_verification.md.
CFG tappe 1-4: verifica circa +50% dopo le analisi dei binding (vettori per passo e mappa dei binding da ottimizzare solo con misure); E0908 non rileva doppie dichiarazioni solo su alcuni percorsi; nessun fuzzing con mutazioni; quota delle azioni diversa da AST/IR (pesi in runtime/flow_execution); duplicazione di bindings, aritmetica e conversioni con run-ir da eliminare al cambio; ricorsione circa 28% più lenta di run-ir; verifica delle definizioni 2-3 volte per raddoppio; il grafo non è usato dalla CLI.
Struct (044, fase 5): run (AST) rifiuta le struct con E0402 (le eseguono run-ir e il grafo); il verificatore si ferma al primo errore per funzione; PrimitiveType contiene anche Struct (nome da rivedere); le struct usano Rc<RefCell>: un overlap di prestiti romperebbe solo per bug dell'analisi (errore Unsupported, non panic); quota campi struct attivi `maximum_struct_fields` (default 65536, E0407); benchmark con una sola serie rumorosa.
Array (045, prima fase): run (AST) rifiuta gli array con E0402 (li eseguono run-ir e il grafo); prima fase limitata ad array 1D di tipi copiabili (1..=1024 elementi, quota runtime maximum_array_elements=65536); benchmark `array_throughput` salvato in `benchmarks/results/2026_12_16_array_execution.csv` (scalatura lineare); fuzzing sugli array non ancora eseguito.
Backend nativo LLVM (046, consolidato): `hplc build` compila l'intero linguaggio attuale in `.exe` nativo tramite `clang -O2`, con drop deterministici (`hpl_buffer_free`, `hpl_list_free`, `hpl_string_release` con RC e quote), stdlib v0.1 (`str_*`, `arg_*`, `file_*`, `sys_exec`, 051), `enum`+`when` (050), `list<T>` (052) e UI Win32 + `.hpls` (049); `list<list<T>>`, target `freestanding`/`wasm32` e `inkwell` restano futuri.
Buffer (042, fase 5): run (AST) non li esegue per scelta; i riferimenti sono handle condivisi con RefCell, quindi l'esclusività è garantita solo dall'analisi statica (un overlap provocherebbe E0402, non un panic); i messaggi E1006 e E1007 non riportano indice e lunghezza; esecutore del grafo circa 20% più lento di run-ir sui buffer.
Buffer e riferimenti (042, fase 4): check segnala E1001 ma il verificatore si ferma al primo errore per funzione; se l'abbassamento fallisce per altri costrutti non supportati il controllo degli spostamenti viene saltato; E0907 e E1001 su ricorsione di moduli non verificati; run-ir e il grafo li eseguono dalla fase 5.
Git inizializzato; snapshot esaminato f9aff17 con tre commit esistenti; questo intervento non crea commit.
Moduli: non garantito isolamento da modifiche concorrenti del filesystem; security/modules/overview.md.
Shell limitata di Codex: Project puo restituire E0001; stessi file/comandi funzionano fuori dalla sandbox.
