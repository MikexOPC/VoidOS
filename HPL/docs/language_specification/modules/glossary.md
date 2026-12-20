# Termini dei moduli

## Scopo
Definire i termini della proposta di collegamento fra file HPL.

## Termini
- Modulo: singolo file sorgente con il proprio ambito di dichiarazioni.
- Importazione: dichiarazione che rende accessibili nomi pubblici di un altro modulo.
- Esportazione: dichiarazione resa accessibile agli importatori con public.
- Dipendenza: modulo richiesto direttamente o indirettamente da un altro modulo.
- Grafo dei moduli: insieme dei moduli e delle loro dipendenze.
- Ciclo di importazione: catena di dipendenze che ritorna a un modulo già nella catena.
- Riesportazione: disponibilità agli importatori di un nome importato da un terzo modulo.
- Radice del progetto: cartella del sorgente passato alla CLI, per questa proposta.
- Percorso canonico: percorso assoluto risolto dal sistema, inclusi i collegamenti simbolici.

## Funzionamento e confini
I termini sono applicati alla specifica approvata e all'implementazione dei moduli locali.
Il glossario generale resta in ../../glossary.md.
