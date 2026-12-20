# 044: struct e array, scelte dell'utente

## Stato e contesto
2026-10-30: scelte dell'utente sulle opzioni della [043](043_struct_e_array_opzioni.md). Nessun codice.
Specifica da approvare: [tipi composti](../../language_specification/composite_types/overview.md).

## Decisioni dell'utente
- Ordine: prima le struct (S1), poi gli array.
- Creazione: chiamata posizionale, `Punto p = Punto(1, 2);`, senza campi nominati.
- Copia: derivata dai campi. Una struct è copiabile se tutti i campi sono scalari, string o struct copiabili;
  altrimenti si sposta come un buffer.
- Array: sintassi `int dati[4]`, lunghezza dopo il nome.

## Interpretazione dichiarata (scelta più semplice, da confermare)
- Il nome della struct è anche il costruttore: una funzione con lo stesso nome è un errore di duplicato.
- I campi non copiabili (buffer) non si leggono per valore: si prestano con `&p.campo` e `&let p.campo` nelle chiamate.
  Prendere un campo non copiabile per valore sarebbe uno spostamento parziale: vietato nella prima fase.
- Il conflitto tra prestiti (E1002) considera la variabile radice: `&let p.a` esclude ogni altro uso di `p` nella chiamata.
- La parola `struct` è nuova e riservata; i tipi struct si riconoscono nelle dichiarazioni anche senza lista fissa.
- Confronto `==` tra struct non esiste; layout in memoria non specificato (nessuna promessa ABI).

## Conseguenze
- Nuovo token `.`; dichiarazioni di tipo al livello superiore; nuovo luogo assegnabile `let p.campo = x;`.
- Il parser deve riconoscere `Tipo nome = ...` quando il tipo è un identificatore: serve un'anticipazione di due token.
- Le regole di movimento e prestito della 042 si estendono ai tipi struct non copiabili.
- Rischio noto: aggiungere un buffer a una struct la rende mobile e rompe il codice che la copiava (accettato).
- Costo: parser, semantica, IR, grafo (passi per i campi), esecutori, diagnostiche. Rimovibile solo prima dell'uso.

## Fasi proposte
1. Specifica approvata (fatto). 2. Lexer, parser e AST (fatto 2026-10-30: parola struct, simbolo punto, dichiarazioni, campi, accessi, assegnazioni e prestiti con percorso; E0117 e E0226 provvisorio). 3. Semantica (fatto 2026-10-30: E1101-E1106, tipo Struct, costruttore, campi, copia derivata, moduli; vedi sotto). 4. IR e grafo (fatto 2026-10-31: tipo Struct, passi Construct/LoadField/BorrowField/StoreField, E1001 sulle struct).
5. Esecutori e quote (fatto 2026-10-31: run-ir, esecutore del grafo, test differenziali e benchmark). 6. Array a lunghezza fissa: decisione [045](../composite_types/045_array_lunghezza_fissa.md).

## Fonti
Quelle di [043](043_struct_e_array_opzioni.md), [042](042_ownership_livello_c_prima_fase.md) e [037](037_base_memoria_e_compatibilita.md).

## Scelte della fase 3 (da confermare)
- Un tipo sconosciuto è un errore (E1105): prima i nomi non riconosciuti erano ignorati. i8, u16, i128, u128, isize e usize restano differiti come float.
- Un parametro `&Punto` si legge (`p.x`) e, se `&let`, si scrive (`let p.x = v`); scrivere attraverso `&` dà E0206.
- Una struct non copiabile non può essere globale (E1106); una copiabile sì.
- Nei moduli le struct si qualificano come le funzioni; le private non sono visibili agli altri moduli.
- Spostamenti e prestiti di struct e campi nel grafo del flusso (E1001) sono la fase 4: finché manca, `check` non li segnala.
