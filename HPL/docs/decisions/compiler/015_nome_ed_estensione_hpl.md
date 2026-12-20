# 015: nome HPL ed estensione dei sorgenti

Stato: scelti esplicitamente dall'utente il 2026-10-14.

## Scopo e contesto
Adottare HPL come abbreviazione di Hardware Programming Language.
Adottare .hpl come estensione ufficiale dei file sorgenti.
La scelta viene registrata ora per evitare percorsi provvisori negli esempi.

## Decisione e funzionamento
Rinominare esempi e fixture sorgenti dall'estensione provvisoria a .hpl.
Aggiornare i relativi riferimenti nei test e nella documentazione.
Aggiornare la documentazione e identificare HPL nell'aiuto della CLI.
Conservare language_compiler come nome tecnico del pacchetto/eseguibile Rust.
Non aggiungere un filtro di estensione: il lettore continua a leggere il percorso fornito.
Il contenuto e la grammatica dei file rimangono quelli concordati.

## Conseguenze e confini
Problema risolto: identità e convenzione dei file sorgenti del progetto.
Beneficiari: chi usa esempi, test e comandi del compilatore.
Costo: aggiornamento dei percorsi, senza variazioni degli algoritmi.
Reversibilità: una futura rinomina richiede aggiornare i riferimenti.
Non è una feature semantica; non modifica il sistema dei tipi o il formato binario.
Non verifica esclusività del nome o associazioni di file installate sul sistema.
Nessuna dipendenza o registrazione di sistema aggiunta.
