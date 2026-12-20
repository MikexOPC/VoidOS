# 024: stringhe e input, regole approvate

## Contesto
Problema: leggere un nome e stamparlo, primo programma interattivo per utenti HPL.
La grammatica riconosce già string, ma tipi ed esecutore non ne completano il supporto.
Regole approvate dall'utente il 2026-10-15 prima dell'implementazione.

## Alternative studiate, 2026-10-15
Rust BufRead::read_line appende a una String e conserva il terminatore.
Restituisce numero di byte, 0 a EOF, oppure errore; consente di distinguere i casi.
Costo per il chiamante: cancellare il contenuto precedente e rimuovere il terminatore.
La documentazione avverte che input senza newline richiede un limite esplicito.
Python input restituisce una nuova stringa senza newline; EOF produce EOFError.
È semplice per letture singole; un ciclo deve gestire l'eccezione per terminare a EOF.
Go Scanner separa avanzamento, testo e controllo Err; ScanLines rimuove CR/LF.
Consente cicli sulle righe con limite di buffer configurabile.
Costo: controllare Err dopo Scan; un token troppo lungo arresta la scansione.
Le fonti descrivono contratti e limiti; non documentano rimpianti degli autori.

## Regole approvate
Stringhe UTF-8 con semantica di valore: assegnare o passare testo non crea alias modificabili.
Dichiarazioni string, let, const, parametri e risultati seguono le regole dei tipi esistenti.
Confronti == e != per contenuto; nessuna conversione implicita o concatenazione iniziale.
Print mantiene formato letterale; %s accetta qualsiasi espressione di tipo string.
Getline() senza argomenti restituisce string e legge una riga dallo standard input.
Rimuove LF o CRLF; conserva altri caratteri e accetta l'ultima riga senza newline.
Riga vuota valida; EOF prima di qualsiasi byte produce errore runtime distinto.
Errori di lettura, UTF-8 non valido o superamento dei limiti producono errori chiari.
Default approvati: 16 KiB per riga, incluso terminatore; 1 MiB di testo vivo nel runtime.
Quote configurabili nell'API Rust, condivise anche con stringhe letterali e copie.
Output inviato prima di attendere l'input, con limite cumulativo già previsto.
Check non legge input e non esegue il programma.

## Scelta e conseguenze
Preferita lettura che restituisce un valore, vicina alla semplicità di Python input.
EOF come errore evita confondere fine input e riga vuota, senza introdurre nuovi tipi ora.
Non basta per cicli che gestiscono EOF normalmente: futura API dedicata da concordare.
Nessuna eccezione catturabile, tipo opzionale o parametro per riferimento aggiunto qui.
Complessità: stringhe nei tipi/valori/quote e I/O testabile nel runtime e nella CLI.
Il primo runtime resta uno strumento ospitato, non definisce l'allocazione per kernel.
Rimozione futura: romperebbe programmi; prima della stabilità richiederebbe migrazione.

## Implementazione dell'interprete
Testo immutabile condiviso tramite Rc: copie di valore senza copie dei byte o alias modificabili.
La quota misura i byte UTF-8 delle allocazioni vive, contati una volta; non include metadati/RSS.
Quando l'ultimo riferimento scompare la quota viene restituita, anche uscendo da scope e frame.
Nessun ciclo di riferimenti possibile: un testo contiene solo byte e il contatore della quota.
API additiva execute_source_with_io con canale di lettura/output iniettato per CLI e test.
Execute_source conserva il contratto: output raccolto e input vuoto, quindi getline produce EOF.
Limiti RuntimeLimits estesi con maximum_input_line_bytes e maximum_text_bytes.
Questa API è ospitata; non fissa il modello della memoria del futuro backend o dei kernel.
Costo misurato del runtime precedente: 351/2482/23094 us contro 313/2114/21337 us.
Campioni da 100/1000/10000 iterazioni, 10 ripetizioni; aumenti fino al 17,4%, delta non isolato.
Accettato per supportare valori testuali e canali verificabili; nessuna ottimizzazione dichiarata.

## Fonti ufficiali
- https://doc.rust-lang.org/std/io/trait.BufRead.html#method.read_line
- https://docs.python.org/3/library/functions.html#input
- https://pkg.go.dev/bufio#Scanner
- https://pkg.go.dev/bufio#ScanLines
- https://doc.rust-lang.org/std/rc/index.html
