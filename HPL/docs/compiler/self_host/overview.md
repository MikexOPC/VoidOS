# Controllo dei tipi nelle assegnazioni self-hosted

## Scopo
La verifica dei rami if costanti è descritta in [branch_verification](branch_verification.md).
Chiamate, condizioni e criteri di passaggio sono in [calls_and_conditions](calls_and_conditions.md).
Applicare VARIABLE-001 ai tipi identificabili durante l'emissione locale.
Ricerca e scelta sono nella decisione typing/053_controllo_assegnazioni_self_hosted.md.

## Funzionamento
EmitState e ExprRes sono definiti in self_host/hplc_types.hpl.
TypeAssignment conserva tipo atteso, tipo ottenuto, posizione e numero precedente di errori.
Hplc_stmt verifica inizializzazioni, elementi di array dichiarati e riassegnazioni let.
La destinazione può essere una variabile, un campo o un elemento indicizzato.
Si confrontano i tipi HPL prima dello store, indipendentemente dal tipo LLVM.
List_new restituisce il marcatore interno list<?>; la destinazione ne determina il tipo.
Due liste già tipizzate devono avere identico tipo, come struct, enum e array.
E0215 indica posizione e token, tipi atteso/ottenuto e suggerimento.
Mostra la riga di sorgente e sottolinea il primo token del valore.
Il numero di errori impedisce la build attraverso il percorso CLI già esistente.
Un errore precedente nell'espressione sopprime il mismatch derivato.
La stampa dei puntatori avanza linearmente senza concatenazioni crescenti.

## Confini
Gli interi restano parzialmente normalizzati da builtin e conversioni esistenti.
Il controllo conserva l'accettazione tra rappresentazioni intere e da double a float.
Intervalli e conversioni numeriche richiedono un intervento dedicato.
L'inizializzazione delle globali usa un percorso distinto, ancora da verificare.
Return espliciti verificati secondo la decisione 054; argomenti e costruttori restano aperti.
La diagnostica eredita HPLC_ERR e le posizioni del sorgente composto degli import.
Il percorso originale del file importato e lo span completo dell'espressione restano aperti.

## Verifica
Pwsh -NoProfile -File scripts/test_self_host_parity.ps1 include la nuova regressione.
Eseguibile separatamente con scripts/self_host/test_assignment_types.ps1.
Sedici casi controllano messaggio completo, posizione, suggerimento e sottolineatura.
Gli stessi casi devono fallire anche in build senza produrre un eseguibile.
Un programma valido verifica i valori assegnati con output ed exit code attesi.
Un identificatore assente verifica la soppressione del mismatch derivato.
Verificati 16 negativi check/build, programma valido con output e soppressione cascata.
Bootstrap finale Stage 3 identico, prefisso SHA256 CB707FB9854C3627, durata 78,56 s.
Parità finale 30 check, 9 confronti e 2 UI superati; durata complessiva 31,16 s.
Cargo test offline: 728 passati, zero falliti, test junction escluso come da handoff.
Fmt e Clippy all-targets con -D warnings superati; warning ambientali sugli hard link.
Controllo whitespace eseguito con cr-at-eol per i file HPL già versionati con CRLF.

## Revisione
- Nomi espliciti e soli separatori nelle funzioni nuove; assenti dipendenze aggiuntive e unsafe.
- Funzioni nuove sotto 30 righe, nuovi file sotto 150 righe e nuove cartelle sotto sei file.
- Hplc_stmt e hplc_types superano già i limiti di 150 righe della checklist.
- Emit_stmt preesistente supera 30 righe e quattro parametri, con annidamento superiore a tre.
- La cartella self_host supera già sei file; la riorganizzazione resta aperta.
- Controllo costante per assegnazione; diagnostica lineare nella lunghezza della riga.
- Benchmark comparativo, copertura strumentata e fuzzing ancora da eseguire.
- Specifica, catalogo errori, sicurezza, changelog e regressioni aggiornati.
- Ricerca su Rust, Go e Zig registrata nella decisione 053.

## Return espliciti
Check_return_type applica E0209, E0210 ed E0215 prima dell'emissione del risultato.
Riconosce presenza/assenza del valore e compatibilità dei tipi identificabili.
Sopprime errori derivati da espressioni già errate e conserva il contesto nei blocchi.
Il risultato float rappresentato inizialmente come double riceve fptrunc prima di ret.
Eseguire scripts/self_host/test_return_types.ps1 oppure la suite completa di parità.
Otto negativi verificano diagnostiche esatte e assenza di eseguibili dopo build fallita.
Un programma restituisce int, bool, string, float e void con output atteso.
Un ulteriore caso verifica la soppressione del mismatch derivato.
I percorsi senza return restano da verificare; gli if costanti sono coperti dalla 057.
Le limitazioni numeriche della decisione 053 restano applicabili.
Verifica return: bootstrap Stage 3 SHA256 47F2C6761BCA0556, durata 47,75 s.
Suite integrata 30 check, 9 confronti, 2 UI e regressioni superati in 72,64 s.
Rust 728 passati con test junction escluso; fmt, Clippy e whitespace superati.
Benchmark comparativo, copertura e fuzzing restano da eseguire anche per questo passo.
