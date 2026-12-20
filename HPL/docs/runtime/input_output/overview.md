# Stringhe e canali del runtime

## Scopo
Collegare print/getline a canali espliciti e verificabili, inclusa la destinazione modificabile.

## Funzionamento
Execute_source_with_io riceve sorgente, ParseLimits, RuntimeLimits e RuntimeChannel mutabile.
StreamChannel adatta BufRead e Write; InputLimits nomina le quote della singola lettura.
Il canale personalizzato dell'host deve rispettare le quote e fornire testo UTF-8 valido.
Il runtime ricontrolla la quota di testo restituito anche per canali personalizzati.
InputRequest e OutputRequest sono condivisi dai due motori, con lo stesso controllo delle quote.
L'adattatore AST converte le categorie di input nei tipi primitivi della IR, senza cambiare HPL.
La CLI usa stdin/stdout; i test usano Cursor, buffer, canali fallibili e osservazione del prompt.
Execute_source usa input vuoto e sink, preservando l'output raccolto nel report.
Ogni parte di print viene scritta e sottoposta a flush prima di proseguire.
Read_line consuma fino a LF o EOF, preserva UTF-8 e rimuove LF o CRLF finali.
Fill_buf/consume permettono di controllare la crescita prima di copiare il frammento.
Il buffer di lettura ammette fino a due byte di terminatore oltre la quota testuale residua.
La stringa finale senza terminatore deve rientrare nella quota viva, altrimenti E0407.
Testi immutabili Rc con contatore condiviso locale all'esecuzione, mai globale.
Drop dell'ultimo riferimento restituisce i byte; copie e parametri condividono i byte immutabili.
Confronto lineare nei byte confrontati; lettura/decodifica lineari nei byte della riga.
Condivisione dei testi in tempo costante, rilascio senza cicli o scansioni del programma.

## Confini
Quote logiche sui byte del testo, non sulle capacità dei Vec, sui metadati Rc o sulla memoria RSS.
EOF è un errore; nessun timeout automatico per l'utente o per un canale ostile dell'host.
Nessun accesso a file/rete/processi aggiunto al linguaggio.
Generazione nativa e allocazione freestanding restano decisioni separate.
Prove, misure e limiti: [rapporto di verifica](verification_report.md).
Accesso modificabile: [contratto](typed_input.md).
