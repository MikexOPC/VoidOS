# Input in una variabile: regole approvate

## Scopo e stato
Definire getline(&let nome), con regole approvate dall'utente il 2026-10-15.
La sintassi di base proviene dall'utente; la decisione 029 registra ricerca e approvazione.
Esempio di conformità: examples/runtime/typed_input/double_program.hpl.
Ricerca e alternative: ../../decisions/runtime/029_input_con_accesso_modificabile_proposta.md.

## Regole approvate
TINPUT-001: getline() conserva firma e comportamento approvati: risultato string.
TINPUT-002: getline(&let nome) ha una sola destinazione e restituisce void.
TINPUT-003: nome indica una variabile visibile, inizializzata e non const.
Sono ammesse variabili locali, parametri modificabili e globali già inizializzate.
Lo scope risolve il nome come nelle assegnazioni let, incluso lo shadowing.
TINPUT-004: destinazioni supportate: string e tutti i tipi interi; il tipo non cambia.
TINPUT-005: string riceve la riga con le regole UTF-8 e LF/CRLF di getline().
TINPUT-006: i tipi interi usano il formato decimale rigoroso di parse_int/parse_<tipo>.
TINPUT-007: nome viene risolto una volta; l'accesso esclusivo dura solo per la chiamata.
Non si può salvare, restituire o passare questo accesso a funzioni ordinarie.
Getline non esegue callback HPL e non permette altri accessi HPL durante la lettura.
TINPUT-008: scrittura unica soltanto dopo lettura, conversione e controllo delle quote riusciti.
Su errore il valore precedente resta; il programma termina secondo le regole runtime attuali.
L'input eventualmente consumato e l'output già scritto non vengono ripristinati.
TINPUT-009: check verifica la chiamata senza leggere input o modificare variabili.
TINPUT-010: restano obbligatorie le inizializzazioni; int numero; continua a essere invalido.
TINPUT-011: & e &let fuori dalla destinazione di getline non introducono espressioni valide.
I token & e let possono essere separati da spazi o commenti secondo le regole lessicali.

## Esempio
```cpp
int main() {
    int numero = 0;
    print("Inserisci un numero: ");
    getline(&let numero);
    print("Il doppio e %d\n", numero * 2);
}
```
Con input 12, stampa 24; con 3000000000, errore di intervallo E0602 senza assegnazione.
L'eventuale overflow del calcolo successivo resta E0403.

## Casi da rifiutare e diagnostiche attese
getline(&let limite) con limite const: modifica non consentita, E0206 esistente.
getline(&let assente): nome non definito, E0204 esistente.
getline(&let attivo) con attivo bool: destinazione di tipo non supportato, E0222.
getline(&let 10) o getline(&let (numero + 1)): atteso nome di variabile.
getline(&numero): richiesta autorizzazione esplicita &let, E0115.
getline(numero): attesa destinazione &let, E0221.
getline(&let primo, &let secondo): numero di argomenti errato, E0214.
int copia = getline(&let numero): risultato void usato come valore, E0218.
funzione(&let numero): accesso modificabile non ammesso per funzioni ordinarie, E0223.
Codici e messaggi esatti: ../../diagnostics/typed_input_errors.md.
EOF, UTF-8, lettura, quota e parsing mantengono le diagnostiche esistenti.

## Confini
Non definisce puntatori generali, riferimenti persistenti, float/double o input bool.
Nessuna gestione recuperabile degli errori o supporto a variabili non inizializzate.
Parse_int/parse_i64 restano utili anche per testo che non proviene dallo standard input.
La grammatica EBNF distingue argument da expression; solo getline accetta mutable_access.
