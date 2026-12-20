# Errori del canale di input/output

## Scopo e funzionamento
Diagnostiche dell'I/O interattivo, associate alla chiamata getline o print nel sorgente.
Messaggi, suggerimenti, riga e colonna sono resi con il renderer delle altre fasi.

| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0501 | Fine dell'input prima di leggere una riga. | Fornisci una riga prima della fine dell'input. |
| E0502 | La riga letta non è UTF-8 valida. | Fornisci testo con codifica UTF-8. |
| E0503 | Impossibile leggere dallo standard input. | Controlla che il canale di input sia disponibile. |
| E0504 | Limite di lunghezza della riga di input superato. | Riduci la riga o aumenta il limite di input. |
| E0505 | Impossibile scrivere sul canale di output. | Controlla che il canale di output sia disponibile. |

## Esempi e confini
`int main() { getline(); }` con input chiuso produce E0501 sulla chiamata.
Lo stesso programma con byte 0xFF seguito da LF produce E0502.
Una riga oltre maximum_input_line_bytes produce E0504, non viene troncata silenziosamente.
Errore host simulato di lettura/scrittura produce E0503/E0505.
Il superamento della quota di testo vivo continua a usare E0407.
L'output scritto prima dell'errore non viene annullato; una scrittura fallita può essere parziale.
Nessuna gestione recuperabile o tipo opzionale aggiunto.
