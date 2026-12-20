# Catalogo degli errori iniziali

## Scopo
Definire codici e messaggi del primo percorso file -> token.

## Codici: [moduli E0801-E0810](modules/error_catalog.md)
| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0001 | Impossibile leggere il file sorgente. | Controlla percorso e permessi del file. |
| E0002 | Il sorgente non è UTF-8 valido. | Salva il file con codifica UTF-8. |
| E0003 | Carattere non riconosciuto dal lexer iniziale. | Usa i simboli della grammatica lessicale. |
| E0004 | Commento di blocco non terminato. | Aggiungi */ per chiudere il commento. |
| E0005 | Limite di dimensione del sorgente superato. | Riduci il sorgente o aumenta il limite. |
| E0006 | Limite di lunghezza della riga superato. | Dividi la riga o aumenta il limite. |
| E0007 | Limite del numero di token superato. | Riduci il sorgente o aumenta il limite. |
| E0008 | Stringa non terminata sulla stessa riga. | Chiudi la stringa prima della nuova riga. |
| E0009 | Carattere nullo nel sorgente. | Rimuovi il carattere nullo. |

## Parser
| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0101 | Atteso un nome valido. | Inserisci un identificatore non riservato. |
| E0102 | Atteso un nome di tipo. | Indica il tipo dichiarato. |
| E0103 | Atteso un valore o un'espressione. | Inserisci un valore, un nome o una chiamata. |
| E0104 | Manca il punto e virgola. | Termina l'istruzione con ;. |
| E0105 | Manca la parentesi tonda di apertura. | Inserisci (. |
| E0106 | Manca la parentesi tonda di chiusura. | Inserisci ). |
| E0107 | Il blocco richiede una graffa di apertura. | Racchiudi il corpo tra { e }. |
| E0108 | Il blocco non è chiuso. | Aggiungi } per chiudere il blocco. |
| E0109 | Manca l'assegnazione del valore. | Inserisci = e il valore iniziale. |
| E0110 | La funzione deve dichiarare il risultato. | Usa function void nome oppure : tipo dopo i parametri. |
| E0111 | Attesa una dichiarazione di variabile o funzione. | Dichiara main, function o una variabile inizializzata. |
| E0112 | Attesa una chiamata o un incremento come istruzione. | Usa una chiamata, nome++ oppure let per riassegnare. |
| E0113 | Limite di annidamento del parser superato. | Riduci l'annidamento del programma. |
| E0114 | Limite del numero di nodi superato. | Riduci il programma o aumenta il limite dei nodi. |

## Controlli semantici iniziali
| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0201 | Il programma dichiara più di un int main. | Mantieni un solo punto di ingresso int main. |
| E0202 | break è usato fuori da un ciclo. | Usa break soltanto dentro while o for. |
| E0203 | continue è usato fuori da un ciclo. | Usa continue soltanto dentro while o for. |
| E0204 | Variabile non definita nello scope corrente. | Dichiara la variabile prima di usarla. |
| E0205 | Nome di variabile già dichiarato nello stesso scope. | Usa un altro nome o un blocco distinto. |
| E0206 | Una variabile const non può essere modificata. | Rimuovi la modifica o dichiara una variabile modificabile. |
| E0207 | La condizione deve avere tipo bool. | Usa un valore bool o un confronto nella condizione. |
| E0208 | L'operando di && o || deve avere tipo bool. | Usa un valore bool o un confronto come operando. |
| E0209 | Una funzione void non può restituire un valore. | Usa return; oppure dichiara un tipo di risultato per la funzione. |
| E0210 | Il return di una funzione con risultato richiede un valore. | Aggiungi un'espressione dopo return oppure dichiara la funzione void. |
| E0211 | Un percorso della funzione con risultato può raggiungere la fine senza return. | Aggiungi un return con valore nei percorsi che raggiungono la fine del corpo. |
| E0212 | Nome di funzione già definito nello stesso file. | Usa un nome diverso per ogni funzione ordinaria. |
| E0213 | La funzione chiamata non è definita nel file. | Controlla il nome o definisci la funzione nel file. |
| E0214 | Il numero di argomenti non coincide con i parametri della funzione. | Passa un argomento per ogni parametro dichiarato. |
| E0215 | Il valore non ha il tipo richiesto da dichiarazione, assegnazione o risultato. | Usa un valore del tipo dichiarato o una conversione esplicita. |
| E0216 | I tipi degli operandi non sono compatibili con l'operatore. | Usa operandi dei tipi richiesti e interi dello stesso tipo. |
| E0217 | Il letterale intero non rientra nel tipo richiesto. | Usa un valore rappresentabile o un contesto intero più ampio. |
| E0218 | Una chiamata void non produce un valore. | Usa la chiamata come istruzione oppure dichiara un risultato. |
| E0219 | Il nome della funzione è riservato a una conversione intera. | Scegli un nome diverso da int, u8, i16, i32, u32, i64 e u64 per la funzione. |
| E0220 | Il nome della funzione è riservato alla lettura di interi da testo. | Scegli un nome diverso da parse_int e da parse_ seguito da un tipo intero per la funzione. |

## Limiti predefiniti
Input con destinazione: E0115, E0221-E0223, [messaggi ed esempi](typed_input_errors.md).
Struct: E0117, E1101-E1107. Array: E0118, E0119, E1201-E1207 ([specifica](../language_specification/composite_types/arrays.md)). Buffer e riferimenti: E0116, E0225, E1001, E1002, E1004, E1005, E1008, E1009, [dettagli](reference_errors.md).
IR: E0701 costrutto non supportato, E0702 limite nodi, [dettagli](intermediate_representation/overview.md).
Grafo del flusso: E0901-E0909, [dettagli](control_flow/overview.md).
Backend LLVM: E1301 costrutto non supportato, E1302 main assente, E1303 errore toolchain clang/LLVM ([dettagli](../compiler/code_generator/overview.md)).
Output: E0301 escape, E0302 formato, E0303 numero argomenti, E0304 tipo argomento, E0305 formato letterale.
Runtime: E0401 main assente, E0402 supporto assente, E0403 overflow, E0404 divisione per zero, E1006 indice del buffer, E1007 dimensione del buffer.
Risorse: E0405 azioni, E0406 chiamate, E0407 memoria logica/output; E0408 globale non inizializzato.
Messaggi, suggerimenti ed esempi: [errori di esecuzione](execution_errors.md).
I/O: E0501 EOF, E0502 UTF-8, E0503 lettura, E0504 riga, E0505 scrittura: [dettagli](input_errors.md).
Testo in interi: E0601 formato, E0602 intervallo: [dettagli](integer_text_errors.md).

[Limiti di sorgente e parser](source/overview.md).

## Confini
UI: [E1402 ed E1403](user_interface/overview.md).
I numeri fuori intervallo del tipo saranno errori dell'analisi semantica, non del lexer.
I test verificano messaggi, codici e posizioni; non dimostrano assenza universale di crash.
