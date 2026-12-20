# Moduli locali: regole approvate il 2026-10-15

## Scopo
Suddividere un programma in file HPL con funzioni pubbliche e dettagli privati.
Termini: [glossario](glossary.md); ricerca: [033](../../decisions/modules/033_moduli_locali_proposta.md).

## Sintassi e visibilita approvate
- MODULE-P01: ogni file e un modulo; #use "calcoli.hpl"; precede tutte le dichiarazioni.
- MODULE-P02: public precede function; senza public la funzione e privata al file.
- MODULE-P03: #use introduce i nomi delle funzioni public definite nel modulo indicato,
  disponibili in tutto il file importatore senza prefisso; nessuna riesportazione implicita.
- MODULE-P04: nomi diversi possono coincidere in moduli indipendenti; due funzioni
  distinte con lo stesso nome visibile in un file sono un errore, anche se non chiamate.
  I vincoli esistenti su nomi riservati e built-in continuano a valere.
- MODULE-P05: usare ripetutamente lo stesso modulo non duplica funzioni o stato.
  Le funzioni risolvono nomi e globali nel proprio modulo, non in quello del chiamante.
  Variabili globali restano private; public su variabili e main e un errore in questa prima fase.
- MODULE-P06: main resta unico ed e ammesso solo nel file passato alla CLI.

## Caricamento ed esecuzione approvati
- MODULE-P07: percorsi letterali UTF-8 non vuoti con estensione .hpl e separatore /,
  relativi al file importatore; niente escape, percorsi assoluti o segmenti .. .
  La destinazione canonica deve restare nella radice del progetto anche tramite collegamenti.
  File assente, illeggibile, non regolare o fuori radice produce un errore sulla direttiva.
- MODULE-P08: caricare solo le dipendenze raggiungibili; niente scansione automatica
  delle cartelle, download, preprocessor o esecuzione durante check/ir.
- MODULE-P09: rifiutare cicli diretti e indiretti mostrando la catena dei file.
- MODULE-P10: durante run/run-ir inizializzare ogni modulo una volta, prima dei suoi importatori.
  Visitare gli import nell'ordine scritto, in profondita; globali nell'ordine del proprio file.
  Terminata l'inizializzazione, eseguire main; un errore interrompe l'esecuzione.
  Restano gli errori esistenti su letture di globali non ancora inizializzate.
- MODULE-P11: limiti configurabili: 128 file, 32 livelli di dipendenze,
  1 MiB totale di sorgenti; mantenere i limiti correnti per file e un limite totale
  di 100000 token e 100000 nodi AST, con massimo 20 diagnostiche per programma.
  I limiti runtime restano condivisi fra i moduli, senza azzerarsi a ogni chiamata.
  Le diagnostiche mostrano file originale, intervallo, codice e suggerimento applicabile.
- MODULE-P12: check, ir, run e run-ir seguono il grafo; lex e parse restano sul singolo file.

## Esempio di conformita da verificare con l'implementazione
calcoli.hpl:
```hpl
public function doppio(int numero): i16 {
    return numero * 2;
}
```
main.hpl:
```hpl
#use "calcoli.hpl";
int main() {
    print("Risultato: %d\n", doppio(21));
}
```
Output verificato in examples/modules/main.hpl: Risultato: 42 seguito da nuova riga.

## Casi non validi richiesti
- Togliere public da doppio: la chiamata in main non trova una funzione accessibile.
- Definire un'altra doppio in main.hpl: conflitto fra nomi di funzioni visibili.
- calcoli.hpl importa main.hpl: ciclo di importazione.
- #use "../calcoli.hpl";: percorso non ammesso.
- Dichiarare main in calcoli.hpl: punto di ingresso in un modulo importato.
Codici e messaggi: ../../diagnostics/modules/error_catalog.md.

## Confini
Niente alias, selezione di singoli nomi, riesportazione, pacchetti o librerie scaricate.
Classi, struct e globali pubbliche restano nel progetto, con regole da definire separatamente.
Print/getline e gli altri built-in restano disponibili senza import.
Public controlla l'accesso: non garantisce compilazione incrementale o tempi di build inferiori.
