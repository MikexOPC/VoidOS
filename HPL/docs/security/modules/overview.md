# Sicurezza del caricamento dei moduli

## Scopo
Limitare letture e risorse dei file richiesti esplicitamente con #use.

## Funzionamento
La radice e la cartella canonica dell'ingresso; i percorsi assoluti e .. sono rifiutati.
Si controllano estensione, destinazione canonica interna e file regolare prima della lettura.
Il lettore limita i byte; lexer/parser limitano righe, token, nodi, errori e profondita.
Il grafo iterativo limita file e catene, inclusi cammini verso moduli gia completati.
Nomi distinti impediscono accessi accidentali a globali e funzioni private di altri file.
Check e ir leggono sorgenti senza eseguire inizializzatori o altri effetti del programma.

## Verifiche
Test di percorsi non ammessi, file assenti, directory, UTF-8 invalido, BOM/CRLF e NUL.
Verificati limiti complessivi, grafi profondi, cicli, errore massimo e troncamenti sintattici.
Su Windows verificati casing equivalente e junction verso una cartella fuori dal progetto.
Errore statico impedisce ogni output e consumo di stdin, in entrambi gli esecutori.

## Rischio residuo
Causa: controllo del percorso canonico e apertura sono operazioni distinte del filesystem.
Una modifica concorrente ostile fra le due puo cambiare il file aperto.
Correzione completa non implementata: servirebbe apertura vincolata tramite handle di directory
con garanzie specifiche del sistema, da studiare senza introdurre unsafe o dipendenze implicite.
I test coprono filesystem stabile; non simulano questa gara o errori a meta lettura del disco.
Non e una sandbox contro un processo locale che puo modificare contemporaneamente i sorgenti.
Non aggiunge API di file/rete/processi ai programmi HPL, ne protezione RSS o timeout reali.
