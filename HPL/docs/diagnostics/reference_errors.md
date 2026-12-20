# Errori di buffer e riferimenti (fasi 2-4)

## Scopo
Elencare gli errori di sintassi e di analisi introdotti da buffer e riferimenti (decisione 042).

## Funzionamento
| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0116 | Un riferimento richiede & o &let seguito da una variabile. | Scrivi &nome per leggere o &let nome per modificare. |
| E0225 | Il nome della funzione è riservato alle operazioni sui buffer. | Scegli un nome diverso da buffer_new, buffer_len, buffer_get, buffer_set e buffer_copy. |
| E1001 | Il valore è stato spostato e non è più disponibile. | Usa buffer_copy(&nome) prima di spostarlo oppure assegna di nuovo la variabile con let. |
| E1002 | L'argomento usa una variabile già passata con &let nella stessa chiamata. | Passa la variabile una sola volta oppure usa solo riferimenti & di lettura. |
| E1004 | Un riferimento non può essere usato come valore. | Passa il riferimento direttamente a un parametro riferimento, senza salvarlo né restituirlo. |
| E1005 | Un buffer non può essere una variabile globale. | Dichiara il buffer dentro una funzione e passalo con & o &let. |
| E1008 | Un parametro riferimento richiede un tipo posseduto. | Usa un parametro per valore: solo buffer e struct ammettono & e &let. |
| E1009 | L'argomento non corrisponde all'accesso del parametro. | Usa &nome per un parametro &tipo e &let nome per un parametro &let tipo. |

E0116: leggi(&10); leggi(&); intervallo sul token che segue la &.
E0225: function void buffer_len() {}; intervallo della funzione.
E1001: buffer b = a; poi buffer_len(&a); anche spostamenti condizionali o dentro un ciclo; intervallo sull'uso.
E1002: copia(&let a, &a); intervallo sull'argomento successivo (&a).
E1004: buffer copia = dati; return dati; let dati = ...; con dati parametro riferimento.
E1005: buffer dati = buffer_new(1); fuori da ogni funzione.
E1008: function void usa(&int numero) {}; intervallo sul parametro.
E1009: riempi(a, ...) o riempi(&a, ...) con parametro &let; somma(&let a) con parametro &.
Riusati: E0206 per &let su una variabile const; E0215 per tipi incompatibili; E0216 per operatori sui buffer;
E0223 per & o &let dati a un parametro per valore, a print, conversioni e parse_*.

## Confini
E1001 è prodotto dall'analisi sul grafo del flusso (fase 4), quindi solo da `check` e da build_control_flow. E1006 e E1007 (runtime) non esistono ancora: fase 5.
Il conflitto E1002 controlla tutti gli usi negli argomenti della chiamata, comprese le chiamate annidate e le espressioni composte.

## Struct (decisione 044, fasi 2-3)
| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0117 | Una struct richiede almeno un campo. | Dichiara almeno un campo, ad esempio int x;. |
| E1101 | La struct contiene sé stessa, direttamente o tramite altre struct. | Rimuovi il campo ricorsivo: una struct ha dimensione finita. |
| E1102 | Nome di struct o di campo già usato. | Usa un nome diverso per ogni struct, funzione e campo della stessa struct. |
| E1103 | Il tipo non ha il campo indicato. | Controlla il nome del campo nella dichiarazione della struct. |
| E1104 | Un campo non copiabile non si può leggere per valore. | Presta il campo con &nome.campo o &let nome.campo in una chiamata. |
| E1105 | Tipo sconosciuto. | Usa un tipo primitivo oppure dichiara una struct con questo nome. |
| E1106 | Una struct non copiabile non può essere una variabile globale. | Dichiara la variabile dentro una funzione e passala con & o &let. |
| E1107 | Le struct sono annidate in profondità eccessiva (massimo 32 livelli). | Riduci l'annidamento: raggruppa i campi in meno livelli di struct. |

E0117: struct Vuota { }; intervallo sul token che segue la graffa di apertura.
E1101: struct Nodo { Nodo succ; }; intervallo sul campo che chiude il ciclo, una volta per ciclo.
E1102: seconda struct con lo stesso nome, nome uguale a una funzione, a un tipo o a buffer_new; secondo campo omonimo.
E1103: p.z, let p.z = 1;, &p.z, &let p.z o un campo su un tipo che non è una struct.
E1104: buffer b = c.dati; con dati di tipo buffer o struct non copiabile; vale anche per Fuori f = x.dentro.
E1105: Ignoto x = 1; in variabili, parametri, risultati e campi. Tipi futuri (i8, u16, i128, u128, isize, usize, float, double, char) restano differiti.
E1106: struct non copiabile (con buffer, anche annidato) fuori da ogni funzione.
Riusati: E0214 e E0215 per il costruttore Punto(1, 2); E0206 per scrivere un campo di una const o attraverso &Punto;
E1002 considera la variabile radice (&let p.a esclude ogni altro uso di p nella chiamata); E1004 vale anche per &Punto usato come valore.
E0216 per ==, ++ e - su struct; E0207 per una struct in una condizione.
