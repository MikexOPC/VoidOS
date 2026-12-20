# Limiti di sorgente e parser

## Scopo
Raccogliere i limiti predefiniti e le convenzioni di posizione della diagnostica.

## Funzionamento
Sorgente: 1 MiB; riga: 16 KiB; token: 100000; errori: 20.
Il raggiungimento del numero massimo di errori interrompe la scansione.
Le posizioni usano righe e colonne da 1; colonne in caratteri Unicode, non byte.
Gli intervalli in byte terminano prima del carattere successivo.
Parser: 32 ingressi ricorsivi per default, tetto configurabile fino a 64, 100000 nodi, 20 errori.
I limiti di profondità e nodi interrompono il parser senza generare altri errori a cascata.

## Confini
I limiti descrivono il percorso Rust; quelli del self-hosted sono documentati separatamente.
