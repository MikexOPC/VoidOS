# Compilatore: prima implementazione

## Scopo
Costruire in Rust il percorso verificabile dal file ai token e all'AST.
Linguaggio: HPL (Hardware Programming Language), sorgenti .hpl.
Il pacchetto Rust mantiene il nome tecnico language_compiler; l'eseguibile si chiama hplc.

## Funzionamento
CLI -> lettore limitato -> lexer -> parser -> AST -> analisi -> IR tipizzata su richiesta.
Per piu file la CLI usa [caricamento e collegamento dei moduli](modules/overview.md).
Il lexer conserva il testo dei token senza convertirne valori o tipi.
La diagnostica usa posizioni a partire da 1 e intervalli in byte UTF-8.
Le stringhe vengono delimitate e conservate senza interpretare gli escape.
Le parole chiave riconosciute e i simboli sono elencati nella grammatica lessicale.
La scansione è iterativa, senza ricorsione, e procede sempre nel sorgente.
Limiti configurabili nella API Rust: byte del sorgente, byte per riga, token ed errori.
La CLI usa i limiti predefiniti documentati nel catalogo degli errori.

## Uso
Per creare lo strumento: cargo build --release --offline --bin hplc.
Da PowerShell nella radice: .\target\release\hplc.exe run examples/runtime/first_program.hpl.
Controllo senza esecuzione: .\target\release\hplc.exe check examples/runtime/first_program.hpl.
Guida completa: [comando hplc](command_line/overview.md).
Da questa cartella: cargo run --offline -- lex examples/lexer/basic_program.hpl.
Per l'AST: cargo run --offline -- parse examples/parser/control_flow.hpl.
Per i controlli iniziali: cargo run --offline -- check examples/semantic_analysis/valid_loops.hpl.
Per eseguire il primo programma: cargo run --offline -- run examples/runtime/first_program.hpl.
Per l'input: .\target\release\hplc.exe run examples/runtime/interactive_program.hpl.
Per le conversioni: .\target\release\hplc.exe run examples/runtime/conversions/integer_conversions.hpl.
Per l'età da tastiera: .\target\release\hplc.exe run examples/runtime/numeric_input/age_program.hpl.
Per input diretto: .\target\release\hplc.exe run examples/runtime/typed_input/double_program.hpl.
Per l'IR: .\target\release\hplc.exe ir examples/intermediate_representation/function_sum.hpl.
Per eseguirla: .\target\release\hplc.exe run-ir examples/ir_execution/interactive_double.hpl.
Per aiuto: cargo run --offline -- --help.
Per verificare: cargo test --offline e cargo fmt --check.
Per il benchmark: cargo bench --offline --bench lexer_throughput.
Per il parser: cargo bench --offline --bench parser_throughput.
L'estensione ufficiale dei sorgenti è .hpl; la CLI non filtra per estensione.

## Confini
L'analisi semantica è parziale; run interpreta il nucleo, senza generare eseguibili nativi.
Classi e tipi decimali restano nelle tappe successive; moduli locali, string e getline disponibili.
Riconoscere token non dimostra che il programma sia grammaticalmente o semanticamente valido.
Il comando parse verifica la sintassi del sottoinsieme; non ne verifica ancora i tipi.
- [Parser: contratti e limiti](parser/overview.md).
- [Controlli semantici iniziali](semantic_analysis/overview.md).
