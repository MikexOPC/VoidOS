# Diagnostica dei componenti UI

## Scopo
Identificare definizioni UI non utilizzabili e dimensioni delle finestre non valide.

## E1402
Stage 0 emette «Componente UI non valido.».
La correzione suggerita è «Controlla definizione, nome, import e ricorsione del componente.».
Si applica a duplicati, nomi UI riservati, componenti ignoti, ricorsione e limiti di espansione.
Due dichiarazioni public component Panel {} nello stesso progetto producono l'errore.
Il self-hosted usa E1402 con dettagli specifici nel formato HPLC_ERR.
Le posizioni dopo l'espansione possono riferirsi al sorgente composto.

## E1403
Stage 0 emette «Dimensioni della finestra non valide.».
La correzione suggerita è «Usa interi compresi tra 1 e 4096 per ciascun asse.».
La forma window("App", 400, 300 -> 0, 1080) {} produce l'errore.
Il self-hosted rifiuta valori letterali fuori intervallo e tipi incompatibili durante check.
I valori calcolati a runtime sono controllati dal runtime prima della creazione del canvas.

## Verifiche e confini
Test esatti dei messaggi in src/ui/components/tests.rs, con casi CLI end-to-end.
Scripts/ui/test_components.ps1 verifica check/build negativi e avvio headless sui due compilatori.
La diagnostica dei file importati dopo espansione richiede ancora una mappatura completa.
