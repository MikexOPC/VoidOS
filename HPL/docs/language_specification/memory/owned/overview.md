# Tipi posseduti e riferimenti, prima fase (specifica proposta)

## Scopo e stato
Definire il primo tipo posseduto e i riferimenti, secondo le scelte del 2026-10-30:
[decisione 042](../../../decisions/memory/042_ownership_livello_c_prima_fase.md).
STATO: specifica approvata il 2026-10-30. Fasi 2-5 realizzate: sintassi, semantica, IR, grafo, controllo degli spostamenti ed esecuzione in run-ir e nell'esecutore del grafo. Il comando run (AST) rifiuta i buffer con E0402.

## Funzionamento
- [buffer](buffer.md): il tipo posseduto, con operazioni e limiti.
- [riferimenti](references.md): `&x` (condiviso) e `&let x` (esclusivo), validi per la durata di una chiamata.
- [spostamenti e rilasci](moves_and_drops.md): quando un valore passa di mano e quando viene rilasciato.
Il controllo avviene sul grafo del flusso (038): disponibilità per gli spostamenti, esclusività per i prestiti.

## Principi
Un valore posseduto ha un solo proprietario. Spostare è il comportamento di default, copiare è esplicito.
Un riferimento non può essere restituito, salvato in una variabile o nascosto in un altro valore.
Per questo la durata è sempre la chiamata e non servono annotazioni di durata (lifetime) nella prima fase.
Nessun comportamento indefinito: indici controllati, memoria azzerata, rilascio deterministico.

## Confini
Non introduce puntatori, array generali, struct, generici, distruttori scritti dall'utente né unsafe.
Riferimenti restituibili o memorizzabili richiederanno annotazioni di durata: decisione futura.
Stringhe e scalari non cambiano: restano copiabili come da [base della memoria](../ownership_foundation.md).
