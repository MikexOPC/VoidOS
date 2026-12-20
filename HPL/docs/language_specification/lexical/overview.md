# Regole lessicali

## Scopo
Definire il testo riconosciuto dal lexer iniziale.

## Funzionamento
Sorgenti UTF-8; identificatori ASCII; spazi e commenti separano i token.
Le sequenze di due simboli sono riconosciute prima del singolo simbolo.
Commenti // fino a fine riga e /* fino al primo */; non sono annidati.
LF, CRLF e CR sono accettati come terminatori e contati come una nuova riga.
Il BOM iniziale viene tollerato dal lettore come marcatura UTF-8; non è un token.
I NUL e i caratteri non riconosciuti fuori dai commenti/stringhe producono diagnostica.
Parole chiave iniziali: int, bool, const, let, function, void, if, else, while,
for, break, continue, return, true, false, public, struct.
Simboli: operatori, punteggiatura, & e il punto '.' degli accessi ai campi (decisione 044).
Main, print e i64 sono nomi riconosciuti come identificatori, non parole chiave.
I NUL sono rifiutati anche all'interno di commenti o stringhe.

## Confini
Il lexer delimita stringhe fra virgolette e preserva il testo; non decodifica escape.
Il simbolo # permette le direttive #use; use resta un identificatore fuori dalla direttiva.
Numeri decimali non interi restano da implementare.
Il catalogo dei tipi non è completato riconoscendo nomi come i64.

## Riferimento
- [Grammatica unica](grammar.ebnf).
Il file comprende anche la sintassi del parser; questo documento riguarda soltanto il lessico.
