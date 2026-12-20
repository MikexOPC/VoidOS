# Libreria standard iniziale

## Scopo
Definire print come prima API esplicita di output.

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
