# Errori di output ed esecuzione

## Scopo e funzionamento
Completare il catalogo con errori statici di print e diagnostiche del primo interprete.
Ogni errore riporta sorgente, intervallo, messaggio e suggerimento tramite il renderer comune.

| Codice | Messaggio | Suggerimento |
| --- | --- | --- |
| E0301 | Escape non riconosciuto nel testo letterale. | Usa soltanto \n, \" o \\. |
| E0302 | Segnaposto non riconosciuto nel formato di print. | Usa %d, %s oppure %% nel formato. |
| E0303 | Il numero di argomenti di print non coincide con il formato. | Passa un valore per ogni %d o %s. |
| E0304 | L'argomento di print non è compatibile con il segnaposto. | Usa un intero per %d e un valore string per %s. |
| E0305 | Print richiede una stringa di formato letterale. | Inserisci un testo tra doppi apici come primo argomento. |
| E0401 | Run richiede un punto di ingresso int main(). | Aggiungi un solo int main() al programma. |
| E0402 | Il programma usa una funzionalità non ancora eseguibile. | Usa bool, tipi interi e string con funzioni, cicli, print e getline. |
| E0403 | Il risultato intero supera l'intervallo del tipo. | Riduci il valore o usa esplicitamente un tipo più ampio. |
| E0404 | Divisione per zero durante l'esecuzione. | Controlla che il divisore sia diverso da zero. |
| E0405 | Limite delle azioni di esecuzione superato. | Controlla i cicli o aumenta il limite di esecuzione. |
| E0406 | Limite delle chiamate attive superato. | Controlla la ricorsione o aumenta il limite delle chiamate. |
| E0407 | Limite delle risorse di esecuzione superato. | Riduci output o valori attivi, oppure aumenta i limiti. |
| E0408 | La variabile non è ancora inizializzata nel percorso eseguito. | Inizializza il globale prima di chiamare funzioni che lo leggono. |
| E0409 | Il valore restituito da main non è un codice di uscita valido. | Restituisci da main un valore da 0 a 255. |
| E1006 | L'indice del buffer è fuori dai limiti. | Usa un indice da 0 a buffer_len(&nome) meno uno. |
| E1007 | La dimensione del buffer è negativa o supera il limite. | Usa una dimensione da 0 al limite maximum_buffer_bytes. |

## Confini
E0301 evidenzia il letterale; E0302-E0305 la chiamata print completa.
Gli errori aritmetici evidenziano l'espressione; i limiti l'azione corrente.
E0403 nelle conversioni intere evidenzia la chiamata completa, dopo la valutazione dell'argomento.
E0401 usa riga 1, colonna 1; E0402 evidenzia il costrutto non supportato.
Per output e memoria si applicano contatori di risorse logiche, non quote esatte dell'allocatore.
E1006 e E1007 evidenziano la chiamata buffer_* che fallisce; il messaggio non riporta indice o lunghezza perché i testi sono fissi.
