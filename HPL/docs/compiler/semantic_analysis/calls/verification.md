# Verifica delle chiamate ordinarie

## Risultati e scopo
Intervento del 2026-10-15: regole della decisione 021 approvate prima del codice.
133 test superati; nuovi messaggi e suggerimenti E0212-E0214 verificati esattamente.
Cargo fmt --check e Clippy --all-targets -D warnings superati.
Verificati intervalli di duplicato, chiamata ignota e arità errata.
Verificati chiamata anticipata, ricorsione diretta/reciproca, globali, annidamento e irraggiungibilità.
Verificati limiti su duplicati e chiamate ignote, errori ordinati e 10000 chiamate consecutive.
Fixture CLI valida e non valida; nessuna esecuzione dei programmi HPL.
Nessuna dipendenza, unsafe o modifica di AST/API pubbliche.

## Prestazioni
Misure release, 50 ripetizioni, salvate in benchmarks/results/function_calls/.
Nuovo carico chiamate 100/1000/5000: 27972/330053/2047635 microsecondi.
Carico funzioni invariato: 20508/255370/1508819 contro 18306/201020/819310 precedenti.
Variazioni circa +12,0%/+27,0%/+84,2%, con costo aggiunto di tabella e scansione delle espressioni.
Carico semantico: 14496/224214/1439749 contro 11025/109005/1269626.
Parse invariato: 7189/101673/1130376 contro 9525/73110/831990 microsecondi.
La variazione anche nel parser impedisce di isolare tutto il delta del nuovo controllo.
Gli aumenti oltre 10% sono registrati e accettati per la nuova verifica statica obbligatoria.
Non si dimostra assenza di regressioni; misure controllate necessarie prima di ottimizzare.
Costo O(n log n), spazio aggiuntivo O(f) per f funzioni; picco memoria non misurato.

## Revisione e limiti
Qualità: nomi, separatori, limiti strutturali e duplicazione controllati.
Velocità: firme prese in prestito, nessuna copia dei nomi; costo e benchmark dichiarati.
Errori: nuovi codici documentati, messaggi e intervalli testati, cascate su firme ambigue soppresse.
Sicurezza: visite iterative, limiti ereditati da parser e diagnostica; nessun crash nei casi verificati.
Specifica: visibilità e arità approvate dall'utente; collisioni dei nomi lasciate aperte.
Manutenibilità: docs, glossario, changelog, esempi e test aggiornati.
Ricerca: Rust, Go e Lua con fonti ufficiali nella decisione 021.
Non verificati tipi di argomenti/risultati, print, conversioni, chiamate a main o import.
Copertura strumentata e cargo-fuzz non eseguiti; copertura completa dei rami non certificata.
