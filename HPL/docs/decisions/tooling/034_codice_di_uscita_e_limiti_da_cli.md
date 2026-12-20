# 034: codice di uscita di main e limiti da riga di comando

Stato: adottata, reversibile.
Data: 2026-10-16.

## Contesto
Run e run-ir rifiutavano ogni valore di main diverso da 0 con E0402.
Il limite di 1000000 azioni e di 128 chiamate non era modificabile dalla CLI.
Un linguaggio che produce eseguibili deve poter comunicare un esito al sistema operativo.

## Opzioni studiate (non verificato su fonti web in questa sessione)
- C: main restituisce int; su POSIX il sistema operativo conserva solo gli 8 bit bassi.
- Rust: main può restituire ExitCode, costruito da u8; evita la perdita silenziosa di bit.
- Go: main non restituisce nulla; l'uscita con codice passa da os.Exit(int).
- Windows accetta codici a 32 bit, POSIX solo 0-255: l'intervallo comune è 0-255.

## Decisione
Il valore restituito da main è il codice di uscita di run e run-ir.
Sono validi i valori da 0 a 255; gli altri producono E0409 senza troncamento.
La fine normale di main resta 0 (ENTRY-003).
Errori di analisi, di esecuzione e di uso della CLI terminano con codice 1.
Un programma che restituisce 1 è quindi indistinguibile da un errore dello strumento.
Opzioni --max-steps N e --max-calls N per run e run-ir; senza opzioni valgono i default.

## Conseguenze
Problema risolto: esito del programma osservabile e limiti legittimi superabili.
Beneficiari: script, test e futuri eseguibili nativi con la stessa regola.
Costo: nuovo codice E0409 e campo exit_code in ExecutionReport.
Rimuovibile: sì; il campo e le opzioni sono isolati.
Il default dei limiti non cambia; ABI e ingresso freestanding restano non definiti.

## Fonti
Nessuna consultata online; le descrizioni sopra vanno verificate con le specifiche ufficiali.

## Precisazione successiva
Fonti verificate, limiti della verifica e distinzione fra contratti: [039](039_verifica_fonti_cli_e_interi.md).
