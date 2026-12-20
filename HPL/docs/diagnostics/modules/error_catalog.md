# Errori dei moduli

## Scopo e funzionamento
Diagnostiche della decisione 033; file, riga e colonna rimangono quelli originali.

| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0801 | Direttiva #use non valida. | Usa #use "file.hpl"; prima delle dichiarazioni. |
| E0802 | Le direttive #use devono precedere le dichiarazioni. | Sposta #use all'inizio del file. |
| E0803 | Public e ammesso solo sulle funzioni ordinarie. | Scrivi public function oppure rimuovi public. |
| E0804 | Percorso del modulo non ammesso. | Usa un percorso relativo .hpl dentro il progetto, con / e senza .. o escape. |
| E0805 | Impossibile leggere il modulo richiesto. | Controlla che il percorso indichi un file sorgente regolare e leggibile. |
| E0806 | Importazione circolare fra moduli. | Rimuovi una dipendenza dalla catena indicata. |
| E0807 | Limite delle risorse del progetto superato. | Riduci file, dipendenze o sorgenti, oppure aumenta i limiti del progetto. |
| E0808 | Un modulo importato non puo definire main. | Mantieni main soltanto nel file iniziale. |
| E0809 | Due funzioni distinte hanno lo stesso nome visibile. | Rinomina una funzione oppure rimuovi una delle importazioni. |
| E0810 | Le importazioni richiedono un contesto di file. | Usa la CLI oppure load_project per analizzare il programma completo. |

## Esempi e confini
E0801: #use 12; oppure #unknown "a.hpl";.
E0802: int numero = 0; #use "a.hpl";.
E0803: public int numero = 0; oppure public int main() {}.
E0804: #use "../a.hpl"; oppure un link che esce dalla radice.
E0805: #use "assente.hpl"; oppure un percorso che indica una cartella.
E0806: a.hpl importa b.hpl che importa a.hpl.
E0807: piu file o byte del massimo configurato, anche con file singoli validi.
E0808: int main() {} dentro una dipendenza.
E0809: due dipendenze definiscono public function doppio(int numero): i16 { return numero; }.
E0810: analyze_source riceve testo con #use e nessuna identita di file.
Punto e virgola mancante riusa E0104; funzione non accessibile riusa E0213.
UTF-8 invalido riusa E0002 sul file letto; non si esegue codice per verificare gli import.
