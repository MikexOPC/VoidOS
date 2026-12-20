# 026: testo in interi, regole approvate

## Contesto
Getline produce string; int/i16/i64 accettano solo valori interi, come approvato nella decisione 025.
Problema: leggere un'età o una quantità e usarla in un calcolo senza conversioni implicite.
Beneficiari: autori dei primi programmi interattivi HPL.
Regole approvate dall'utente il 2026-10-15, prima del codice; conversioni numeriche invariate.

## Confronto verificato il 2026-10-15
Rust str::parse usa il tipo richiesto e restituisce un Result, con errori di formato/intervallo.
La lettura intera rigorosa evita conversioni parziali; il chiamante deve gestire l'errore.
Go strconv.ParseInt prende testo, base e ampiezza, restituendo valore ed errore.
Distingue sintassi e intervallo; la configurazione della base amplia le forme ammesse.
Il chiamante deve controllare l'errore anche quando viene restituito un valore.
Python int accetta testo, spazi esterni, segno e altre forme, inclusi separatori ammessi.
Gli interi non hanno una larghezza i16/i64; il parsing segnala formato invalido con ValueError.
La flessibilità facilita l'input ma richiederebbe più regole rispetto al nucleo HPL attuale.
Questi costi sono valutazioni del progetto; le fonti non documentano rimpianti degli autori.

## Regole approvate
parse_int(testo) restituisce i16; parse_i64(testo) restituisce i64.
Esattamente un argomento string, valutato una sola volta; nessuna modifica al testo sorgente.
Forma ammessa: segno ASCII + o - facoltativo seguito da almeno una cifra ASCII 0..9.
Base 10 soltanto, zeri iniziali ammessi; -0 e +0 valgono 0.
L'intera stringa deve corrispondere: niente spazi, separatori, prefissi o parti decimali.
Vuoto, segno isolato o caratteri non ammessi producono errore runtime di formato.
Un intero valido ma fuori intervallo produce errore runtime di intervallo, distinto dal formato.
Formato verificato per l'intera stringa prima dell'intervallo, così 999999x è sempre formato errato.
Check verifica arità e tipi; non esegue il parsing, nemmeno sui letterali.
Quindi parse_int("abc") supera check ma fallisce quando viene eseguito.
I nomi delle due API non possono essere ridefiniti come funzioni ordinarie.
Il programma termina alla prima diagnostica runtime; nessun errore recuperabile aggiunto qui.
Le funzioni si trovano nella libreria standard iniziale, senza import nel primo esecutore.

## Programma obiettivo
```cpp
int main() {
    print("Quanti anni hai? ");
    int anni = parse_int(getline());
    print("Tra un anno avrai %d anni.\n", anni + 1);
}
```
Il calcolo anni + 1 conserva i normali controlli di overflow i16.

## Complessità e reversibilità
Costo: firme di due API, validazione decimale lineare, accumulo controllato e diagnostiche.
Nessun nuovo tipo, costrutto, keyword, accesso a risorse o dipendenza esterna.
Le quote di testo/input già esistenti continuano ad applicarsi; nessuna copia del testo richiesta.
Rimuovere o cambiare le API romperebbe programmi: servirebbe una migrazione.
Gestione recuperabile degli errori, trim, altre basi e numeri decimali restano decisioni separate.

## Implementazione prevista
API Rust pure parse_i16_text e parse_i64_text nella standard library, senza dipendenze aggiunte.
Validazione ASCII completa, poi parsing controllato i64 della libreria Rust e restrizione i16.
Nuovi errori IntegerTextError: E0601 formato, E0602 intervallo; E0220 nome API ridefinito.
L'analisi riconosce le firme predefinite; run usa le azioni Call già presenti.
Nessun nuovo accesso a risorse o rappresentazione dei valori; nessuna copia delle stringhe.
Confronto runtime: campioni da 1000 iterazioni fino a +62,4%, ripetizioni +54,4% e +4,9%.
Su 10000 iterazioni: da +2,6% a +11,7%; campioni e limiti registrati nel rapporto della libreria.
Variazioni oltre 10% accettate per questa estensione richiesta, con rischio prestazionale esplicito.
I campioni non isolano la causa; nessuna affermazione di accelerazione o assenza di regressione.

## Fonti ufficiali
- https://doc.rust-lang.org/std/primitive.str.html#method.parse
- https://doc.rust-lang.org/std/primitive.i64.html#method.from_str_radix
- https://pkg.go.dev/strconv#ParseInt
- https://docs.python.org/3/library/functions.html#int
