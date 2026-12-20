# Controllo del nucleo dei tipi

## Scopo
Verificare bool, interi e string senza eseguire il programma; int equivale a i32.

## Funzionamento
La tabella delle firme è costruita una volta e condivisa per riferimento con il resolver.
Ogni binding conserva il tipo dichiarato; ogni espressione ha un tipo e un suggerimento in arena.
Primo passaggio iterativo: suggerimenti da nomi, operatori e firme delle chiamate.
Secondo passaggio iterativo: propagazione del contesto e verifica in postordine.
Il contesto numerico seleziona l'intervallo dei letterali, senza convertire variabili già tipate.
Il segno negativo diretto permette il minimo intero senza accettare la magnitudine positiva da sola.
Assegnazioni, parametri e risultati confrontano tipi esatti; operatori verificati separatamente.
Errori e firme non risolte producono un tipo non verificabile, evitando errori a cascata.
Le conversioni intere verificano un solo argomento intero e il tipo della destinazione.
Il contesto dell'argomento conserva il suggerimento intero, oppure usa quello della conversione.
Il modulo privato conversions raccoglie queste regole; firme e API di analisi restano invariate.
Le API parse_int/parse_<tipo> richiedono string e restituiscono il tipo intero omonimo (int = i32); check non legge il testo numerico.

## Confini
Print/getline e conversioni intere hanno controlli dedicati; altri tipi e conversioni restano differiti.
Il successo di check non certifica l'intero linguaggio.
Non valuta aritmetica costante o errori di esecuzione; nessuna nuova fase dell'AST o API pubblica.
Ricerca e regole nella decisione 022 e language_specification/variables/primitive_types.md.

## Verifiche
- [Risultati e limiti](verification.md).
- [Conversioni intere: funzionamento e verifiche](conversions/overview.md).
