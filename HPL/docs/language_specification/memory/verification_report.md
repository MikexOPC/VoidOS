# Verifica della base della memoria, 2026-10-16

## Scopo e modifica
Conferma dell'utente: stringhe condivise come ora, senza spostamento implicito del sorgente.
Base normativa in ownership_foundation.md, ricerca 037 e piano tecnico CFG 038.
Decisione 039 integra le fonti di CLI/interi senza riscrivere le decisioni storiche.
Aggiornati stato di Git/test, indici, glossari, roadmap, changelog e note obsolete su main.
Nessuna modifica a src/, grammatica, API, dipendenze o comportamento degli esecutori.

## File e dimostrazione
- docs/decisions/memory/037_base_memoria_e_compatibilita.md.
- docs/decisions/intermediate_representation/038_piano_grafo_del_flusso.md.
- docs/decisions/tooling/039_verifica_fonti_cli_e_interi.md.
- docs/language_specification/memory/ e docs/intermediate_representation/control_flow/.
- examples/runtime/memory/shared_strings.hpl e output atteso.
- tests/end_to_end/memory/ e test aggiunto in tests/runtime/programs.rs.
L'esempio nella specifica coincide con il sorgente versionato; fixture e output sono confrontati.
Il test verifica origine ancora utilizzabile dopo copia, parametro/risultato e riassegnazione della copia.

## Esiti
Cargo test --offline --quiet: 471 test passati, 0 falliti, 0 ignorati.
Cargo clippy --offline --all-targets -- -D warnings: superato.
Formatter standard eseguito; verifica finale con cargo fmt --check.
Run e run-ir sull'esempio: output ciao altro ciao e nuova riga, exit code 0.
Verificati git diff --check, link locali, corrispondenza del blocco HPL e limiti documentali.
Nuovi file doc entro 80 righe e cartelle entro 6 file; test entro 150 righe/file e 30/funzione.

## Checklist
Qualita: test con nome esplicito e separatore; nessun commento esplicativo o codice morto aggiunto.
Velocita: nessun algoritmo/runtime modificato, nessuna ottimizzazione; benchmark non ripetuti.
Errori: nessun codice nuovo; i casi non validi rimandano alle diagnostiche gia implementate.
Sicurezza: nessun nuovo accesso o costrutto di memoria, unsafe o dipendenza.
Specifica: stringhe preservate come approvato; nessuna grammatica sperimentale introdotta.
Manutenibilita: aggiornati docs, glossari, indici, stato verificato e changelog nello stesso intervento.
Ricerca: fonti ufficiali Rust/Go/Swift/Zig per memoria; rustc/LLVM/Go per il piano CFG.
Le fonti e le differenze sono nelle 037/038; non vengono attribuiti rimpianti non documentati.

## Confini e problemi aperti
CFG, analisi dei prestiti e tipi posseduti non sono implementati da questo intervento.
Prima del codice CFG vanno concretizzati modello Rust, quote e diagnostiche della prima tappa.
Le prove di overflow dei contatori, coverage/fuzzing strumentato e altri OS non sono ripetute.
Alcune fonti storiche C/POSIX restano non verificate: accesso browser fallito, dettagli nella 039.
Il massimo mediano del CSV degli interi e +8,5%; non e una nuova misura o garanzia prestazionale.
Limite preesistente di AGENTS.md: la radice contiene 7 file, oltre il massimo di 6.
AGENTS.md e CLAUDE.md non sono stati spostati o cancellati per rimediare a un limite fuori da questo compito.
Nessun commit o aggiornamento dell'installazione necessario: il codice del compilatore e invariato.
