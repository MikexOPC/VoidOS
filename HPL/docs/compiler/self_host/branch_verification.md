# Verifica dei rami if costanti

## Scopo
Rilevare errori statici nei rami che l'emissione ottimizzata elimina.
La decisione 057 descrive ricerca, architettura e costo del passaggio aggiuntivo.

## Funzionamento
EmitState identifica il passaggio di verifica tramite is_verifying.
Check visita entrambi i rami e scarta la rappresentazione transitoria.
Build, modalità legacy ed emit-llvm verificano prima e compilano dopo il successo.
I passaggi usano stati distinti; gli errori della verifica bloccano l'emissione finale.
Le statistiche pubblicate appartengono al passaggio ottimizzato.
Nei rami costanti lo stato dei move in uscita segue solo il percorso selezionato.
Il ramo alternativo viene analizzato dalla disponibilità presente prima dell'if.
Le variabili locali dei blocchi restano soggette alla normale uscita dallo scope.

## Verifiche
La suite chiamate/condizioni comprende sei nuovi negativi nei rami scartati.
Copre inizializzazioni, return, nomi, arità, condizioni else-if e while annidati.
Ogni negativo verifica diagnostica completa, fallimento build e assenza di eseguibile.
Il programma valido controlla che un move in if(false) lasci disponibile il buffer.
Verifica anche move alternativi dello stesso buffer in if(true)/else.
Un negativo dedicato verifica check/build e diagnostica esatta per il move del ramo selezionato.
L'esecuzione deve mantenere l'output precedente, senza eseguire il ramo eliminato.
La suite Rust self-hosted verifica ancora le statistiche dead_branches e il fixed-point.

## Confini
La build valida esegue due attraversamenti: il tempo aggiuntivo serve alla verifica.
L'IR transitorio resta un costo di memoria fino all'analisi semantica separata.
La fusione della disponibilità nei rami dinamici richiede ancora lavoro dedicato.
Restano aperti tipi numerici completi, globali, builtin e percorsi senza return.
Il codice dopo return e i limiti contro input ostili richiedono campagne dedicate.

## Revisione
- Funzione nuova con tre parametri, sotto 30 righe, soli separatori e nomi espliciti.
- Nessuna dipendenza o unsafe aggiunti; stati di verifica ed emissione separati.
- Riutilizzati parser, controlli e diagnostiche esistenti, con regressioni integrate.
- Costo di due attraversamenti documentato; nessun miglioramento prestazionale dichiarato.
- File nuovo sotto 80 righe; violazioni strutturali preesistenti restano nell'overview.
- Fuzzing, copertura e picco di memoria ancora da misurare.

## Esito della verifica finale
Fixed-point Stage 3 SHA256 B911DB02D5A503D2, bootstrap completato in 133,94 s.
Suite integrata 135,31 s: 30 check, 9 confronti, 2 UI e 40 negativi check/build passati.
I negativi comprendono 16 assegnazioni, 8 return, 15 chiamate/condizioni e 1 move selezionato.
Rust 728 passati, zero falliti, test junction escluso come da handoff.
Cargo fmt, Clippy all-targets -D warnings e whitespace con cr-at-eol superati.
Presenti warning ambientali della cache incrementale sugli hard link.
Benchmark check su 100/1000/5000 chiamate: mediane 69,45/97,50/1260,44 ms.
Risultati in benchmarks/results/self_host/20261219_221907_check_calls.json.
Confronto con la baseline precedente: 100 chiamate circa +13,9%; altri due casi inferiori.
Le tre ripetizioni includono avvio processo e mostrano variabilità; confronto non conclusivo.
Il costo del passaggio aggiuntivo della build è giustificato dalla correzione (057).
Il costo isolato della build e il picco di memoria restano da misurare.
