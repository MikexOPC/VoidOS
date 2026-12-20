# Analisi semantica iniziale

## Scopo
Applicare regole già concordate: unicità dell'ingresso e contesto di break/continue.
Risolvere variabili, parametri e globali, controllare duplicati e modifiche a const.
Verificare condizioni e operandi logici di categoria nota: devono essere bool.
Verificare forma dei return espliciti nelle funzioni ordinarie: void o risultato dichiarato.
Verificare che nessun percorso riconosciuto di una funzione con risultato arrivi alla fine.
Verificare nomi, duplicati e arità delle chiamate ordinarie secondo la decisione 021.
Verificare compatibilità bool e interi in variabili, argomenti, risultati e operatori.

## Funzionamento
Check_source richiama il parser e restituisce subito eventuali errori lessicali/sintattici.
Visita iterativa delle istruzioni di ogni funzione, con profondità dei cicli nel contesto.
La profondità dei cicli riparte da zero per ogni funzione.
La stessa visita controlla i return usando la firma corrente, senza visita aggiuntiva.
Il modulo privato function_context sostituisce loop_context; AST e API pubbliche invariati.
Il modulo return_paths usa postordine iterativo e una tabella di completamento/break per istruzione.
L'analisi dei percorsi è separata dai controlli su istruzioni irraggiungibili, che restano attivi.
Il parser marca esplicitamente l'ingresso int main nell'AST.
Gli errori sono ordinati per posizione e limitati dal massimo configurato nel parser.
Non vengono eseguiti programmi.
I progetti collegano gli AST con nomi distinti per modulo prima dei controlli esistenti.
I binding conservano la categoria dichiarata; le espressioni sono visitate in postordine iterativo.
La tabella delle categorie ha un elemento per nodo espressione, limitato dal parser.
Function_calls costruisce una tabella delle firme e scorre l'arena delle espressioni senza ricorsione.
La tabella delle firme è condivisa con il resolver; due visite iterative inferiscono e verificano i tipi.
I letterali sono controllati nel tipo atteso; gli altri tipi e le conversioni restano differiti.
Analyze_source espone AST, tipi e diagnostiche per l'interprete; check_source conserva il contratto.
Output_validation controlla formato e argomenti di print tramite la libreria di formato indipendente.
Getline distingue zero argomenti (string) e destinazione &let string e interi (void).
MutableAccess richiede binding modificabile; altri contesti di chiamata sono rifiutati.

## Uso e confini
Cargo run --offline -- check examples/semantic_analysis/valid_loops.hpl.
Check verifica soltanto questi controlli iniziali; non certifica tipi o sicurezza della memoria.
La CLI segnala esplicitamente che il controllo dei tipi è parziale.
Tipi, chiamate speciali e assenza di main sono tappe successive.
Scope e shadowing seguono le regole approvate nella decisione 017.
Nomi, argomenti e risultati delle chiamate ordinarie sono verificati per il nucleo dei tipi.
Decisione 018: tipi non classificati restano non verificabili; nessuna conversione implicita.

## Buffer e riferimenti (decisione 042, fase 3)
Il tipo buffer e le cinque operazioni buffer_* hanno firme fisse in semantic_analysis/buffer_operations.rs.
Ogni parametro ha un accesso (valore, & condiviso, &let esclusivo): gli argomenti devono corrispondere (E1009).
Un parametro riferimento si inoltra senza marcatore ma non si usa come valore (E1004); solo buffer ammette & (E1008).
Nella stessa chiamata &let x esclude ogni altro uso diretto di x (E1002). Buffer globali e nomi buffer_* riservati: E1005, E0225.
Spostamenti (E1001) e rilasci non sono analizzati qui: fase 4, sul grafo del flusso.

## Struct (decisione 044, fase 3)
Declarations/struct_table costruisce la tabella delle struct prima delle firme: nomi unici (E1102), campi (E1102, E1105).
Declarations/struct_cycles cerca i cicli con una visita iterativa (E1101) e deriva la copiabilità dai campi, in tempo lineare.
ExpressionType::Struct(StructId) identifica il tipo; il nome della struct è anche il costruttore posizionale (E0214, E0215).
Letture p.a.b, assegnazioni let p.a = v e prestiti &p.a / &let p.a risolvono il percorso (E1103); un campo non copiabile non si legge per valore (E1104).
I nomi delle struct dei moduli sono qualificati come le funzioni (@modulo:Nome); le struct private non sono visibili agli altri moduli.
Spostamenti, prestiti di campi e rilasci sul grafo del flusso, IR ed esecuzione sono la fase 4-5: run e run-ir rifiutano ancora le struct.
