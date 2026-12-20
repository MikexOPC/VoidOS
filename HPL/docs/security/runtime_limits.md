# Limiti verificati del runtime

## Scopo
Impedire esecuzione senza limite nel nucleo supportato, senza ricorrere allo stack dell'host.

## Funzionamento
Ogni azione consuma un passo; ogni chiamata crea un frame entro la quota configurata.
Azioni pendenti, valori, binding attivi e byte di output hanno quote controllate prima di crescere.
Scope e frame rilasciano i contatori dei binding quando vengono abbandonati.
Testo immutabile con conteggio dei riferimenti; ogni allocazione conta una volta nella quota viva.
Uscite da scope/frame e sostituzioni restituiscono i byte quando scompare l'ultimo riferimento.
Letture controllate prima della crescita: limite di riga e spazio testuale residuo, con 2 byte per CRLF.
Il testo decodificato deve comunque rientrare nella quota residua, senza contare CRLF.
Il testo UTF-8 non viene troncato a metà carattere al raggiungimento del limite di output.
Somma, sottrazione, prodotto, negazione, divisione e incremento interi usano controlli espliciti.
Le conversioni intere riusano gli stessi controlli di intervallo, senza cast con perdita di bit.
Il parsing decimale valida l'intero testo prima dell'intervallo, con accumulo controllato in Rust.
Nessuna copia del testo; costo lineare nei byte, che non sono passi separati della quota di azioni.
Letture di globali non ancora inizializzati producono E0408.

## Verifiche e confini
Test su ciclo infinito, ricorsione, 10000 termini, quote nulle e riuso dei binding nei cicli.
Test su overflow, minimo negativo, divisione per zero e limite UTF-8 in byte.
I limiti del sorgente e dei nodi restano quelli delle fasi precedenti.
Non sono quote esatte di heap/RSS, né una scadenza temporale; i default non garantiscono assenza di OOM.
L'attesa di input è bloccante; canali Rust personalizzati sono implementazioni fidate dell'host.
Un guasto di scrittura può avere inviato una parte del testo prima dell'errore E0505.
Nessun unsafe o dipendenza esterna aggiunto; nessuna prova universale di sicurezza.
