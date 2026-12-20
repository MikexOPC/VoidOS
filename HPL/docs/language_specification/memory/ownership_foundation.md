# Base della memoria, 2026-10-16

## Scopo e stato
L'utente conferma stringhe immutabili condivise, mantenendo utilizzabile il valore originale.
Decisione [037](../../decisions/memory/037_base_memoria_e_compatibilita.md), che precisa la 036.
Queste regole descrivono il nucleo attuale; non dichiarano implementato un controllo dei prestiti.

## Regole confermate
MEMORY-001: bool e interi si copiano per valore, senza invalidare la variabile sorgente.
MEMORY-002: dichiarare o assegnare una string da un'altra string lascia entrambe utilizzabili.
MEMORY-003: parametri e risultati string seguono la stessa regola di copia per valore.
MEMORY-004: i byte delle stringhe sono immutabili; let sostituisce il valore del solo binding.
MEMORY-005: le copie possono condividere l'allocazione; non e garantita duplicazione fisica.
MEMORY-006: const impedisce riassegnazioni come gia specificato; non introduce nuovi tipi.
MEMORY-007: getline(&let nome) resta un accesso limitato alla chiamata, non salvabile.
La sostituzione dopo input riuscito e le quote restano quelle delle decisioni 024/029.
L'accesso di getline non autorizza riferimenti generali ne modifica dei byte condivisi.
La quota di testo vivo conta l'allocazione condivisa una sola volta, come nel runtime attuale.

## Esempio eseguibile
```hpl
function identita(string testo): string {
    return testo;
}

int main() {
    string originale = "ciao";
    string copia = originale;
    string restituita = identita(originale);
    let copia = "altro";
    print("%s %s %s\n", originale, copia, restituita);
}
```
File: examples/runtime/memory/shared_strings.hpl; output: ciao altro ciao e nuova riga.
Fixture equivalente: tests/end_to_end/memory/shared_strings.hpl.
Nessun uso di originale diventa un errore di valore spostato.

## Casi non validi gia specificati
Dentro main, string testo = 1; produce E0215, tipo incompatibile.
Dentro main, const string testo = "a"; let testo = "b"; produce E0206.
Dentro main, string testo = "a" + "b"; produce E0216, operatore non supportato.
Non si aggiungono codici diagnostici in questa precisazione.

## Direzione futura, non ancora semantica implementata
Per futuri tipi che possiedono risorse: proprietario unico e prestiti verificati staticamente.
Scalari e stringhe non diventano risorse esclusive per effetto di quella direzione.
Prima di rendere utilizzabile un tipo posseduto servono regole concordate per move,
riassegnazione, passaggio/risultato, fine scope, rami, cicli e possibili accessi ai globali.
Riferimenti, prestiti restituiti, durata, allocatori e distruttori restano da concordare.
Niente sintassi provvisoria, accesso a memoria non inizializzata o allocatore implicito aggiunto ora.

## Sequenza e confini
Prima: contratto CFG, conversione e verificatore interni sul linguaggio esistente.
Poi: analisi di disponibilita/durata e specifica di un solo nuovo tipo posseduto.
Infine: quel tipo e i suoi controlli diventano disponibili insieme, con esempi e test negativi.
Non esiste una fase pubblica con puntatori/array sicuri dichiarati ma controlli ancora assenti.
La semantica di unsafe e un progetto distinto, non una scorciatoia per rinviare i controlli.
