# Libreria standard iniziale

## Scopo
Definire print e le prime funzioni portabili scritte in HPL.

## Moduli sorgente

Stage 0 risolve `#use "std/fs/path.hpl";` anche dai moduli annidati.
Il builder VoidOS passa la directory assoluta HPL/std in HPL_STD_ROOT.
Per usare hplc direttamente da PowerShell nella radice di VoidOS:

```powershell
$env:HPL_STD_ROOT = (Resolve-Path HPL/std).Path
HPL/target/debug/hplc.exe check userspace/hpl/probe.hpl
```

Senza questa variabile tutti gli import restano locali. Il modulo memory/buffer
usa std/core/range, quindi richiede la radice configurata.

| Modulo | Contratto |
| --- | --- |
| core/range.hpl | range_fits ammette intervalli vuoti al limite. clamp_int richiede estremi ordinati. |
| memory/buffer.hpl | buffer_fill_range rifiuta intervalli e byte invalidi prima della scrittura. buffer_find_byte restituisce -1 se assente. buffer_move_range gestisce sovrapposizioni e valida entrambi gli intervalli prima di scrivere. |
| collections/search.hpl | list_find_int restituisce il primo indice o -1. list_lower_bound richiede ordine crescente e restituisce la posizione di inserimento prima dei duplicati. list_upper_bound restituisce quella dopo i duplicati, list_count_sorted conta le occorrenze. |
| text/strings.hpl | text_starts_with e text_ends_with confrontano byte. text_find_byte restituisce un offset in byte o -1. text_trim_spaces rimuove solo spazi ASCII alle estremità. |
| text/utf8.hpl | utf8_width_at restituisce la larghezza in byte o zero. utf8_count conta valori scalari o restituisce -1. utf8_byte_offset converte un indice di scalare, ammette la fine e valida il prefisso attraversato. |
| io/console.hpl | console_read_int usa getline e parse_int con i relativi errori. console_write_line aggiunge un newline. |
| fs/path.hpl | path_name prende il testo dopo l'ultimo slash. path_extension ignora il punto iniziale e restituisce il suffisso senza punto. path_parent ignora gli slash finali e restituisce / per la radice o . per un nome relativo semplice. Nessun accesso al disco. |

## Analisi dei file di testo

text_ascii_space riconosce 9-13 e 32. text_word_count usa questi separatori.
text_count_byte conta le occorrenze di un byte. text_line_count conta i LF
e l'eventuale ultima riga priva di LF. Un file vuoto ha zero righe.
Gli accenti combinati contano come scalari distinti. Non si contano grafemi.

Su VoidOS hplwc accetta un percorso via argv, legge il file intero e conta
righe, parole, scalari e byte. Compilarlo con --text-files-only per rifiutare
NUL interni prima di esporre la stringa. Il runtime conserva la lunghezza
dell'ultimo file privo di NUL fino alla sua liberazione o sostituzione.
Le altre stringhe usano strlen. Il limite complessivo dei testi vivi e 16 MiB.
Le operazioni di testo sono verificate con run, run-ir e Stage 0 nativo.
Per file e argomenti della riga di comando usare il programma nativo.

## Funzionamento
La libreria di formato decodifica testo letterale e produce parti testuali e segnaposto.
Parse_decoded_format, interno al crate Rust, analizza testo già decodificato per l'esecutore IR.
Parse_format continua a decodificare il sorgente una sola volta prima dello stesso parser di formato.
Dipende solo dalla diagnostica; non conosce AST, analisi semantica o esecutore.
L'analisi confronta parti e argomenti; il runtime rende le parti usando valori verificati.
Print non è una parola chiave e restituisce void.
%s accetta valori string; getline() legge una riga UTF-8 e restituisce string.
Getline(&let nome) restituisce void e aggiorna string e interi soltanto dopo input valido.
Il runtime collega queste API ai canali espliciti della CLI o ai canali iniettati nei test.
Parse_int e parse_<tipo> accettano testo decimale rigoroso e producono interi con intervallo controllato.
API Rust aggiunte: parse_integer_text(testo, IntegerKind), pura, senza AST o dipendenze dal runtime.
Il modulo integer_text valida il formato prima della rappresentabilità e non copia le stringhe.

## Confini
Il primo esecutore non supporta ridefinizioni di print/getline o formati dinamici.
Getline segnala EOF come errore; la gestione recuperabile della fine input resta futura.
Nessuna API implicita di file, rete o processi.
Dettagli e verifiche del testo numerico: [integer_text](integer_text/overview.md).
