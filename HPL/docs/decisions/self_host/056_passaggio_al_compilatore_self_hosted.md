# 056 - Passaggio al compilatore self-hosted

## Scopo
Definire le verifiche per rendere hplc_self il compilatore predefinito.
Il cambiamento del comando predefinito sarà un intervento successivo verificabile.

## Confronto
- Rust usa uno stage0 precedente e più stadi, con confronto finale same-result.
  Costo: gestire compatibilità e artefatti dei diversi stadi.
- Go permette bootstrap da una toolchain precedente, gccgo o la catena storica C.
  Costo: versioni minime e disponibilità del compilatore sui sistemi moderni.
- GCC usa bootstrap a tre stadi e confronto degli stadi finali.
  Un confronto fallito richiede indagine su compilazione o differenze della piattaforma.
Rimpianti storici specifici non verificati nelle fonti consultate.

## Decisione
Conservare Stage 0 Rust come bootstrap e recovery durante la transizione.
L'uguaglianza attuale confronta LLVM IR, non l'intero eseguibile Windows.
Il fixed-point è uno dei criteri di passaggio, insieme alle verifiche seguenti.

## Criteri verificabili
1. Bootstrap da checkout pulito e Stage 2/Stage 3 con LLVM IR identico.
2. Matrice di ogni costrutto della specifica con positivi e negativi self-hosted.
3. Check/build dei negativi devono fallire prima del backend nativo.
4. Parità differenziale degli esempi applicabili, con stdin versionato per gli interattivi.
5. Tipi, chiamate, condizioni, globali, return e percorsi non raggiungibili verificati.
6. Ownership su rami/cicli e overflow allineati alle regole della specifica.
7. Limiti espliciti su input, profondità e diagnostiche; campagna ostile ripetibile.
8. CLI e diagnostiche documentate con test dei contratti richiesti dagli strumenti.
9. Suite Rust e self-hosted verdi; esclusioni ambientali dichiarate nel rapporto.
10. Benchmark di tempo/memoria salvati e regressioni valutate secondo AGENTS.md.
11. Runtime C e clang identificati come dipendenze della build nativa.
12. Procedura di recovery Stage 0 eseguita prima del cambio del launcher.

## Stato e conseguenze
Disponibili fixed-point e suite parziale di parità, assegnazioni e return.
Questo intervento aggiunge chiamate ordinarie e condizioni nei percorsi analizzati.
Restano aperti controlli numerici completi, globali, rami saltati e robustezza generale.
Il target iniziale resta Windows nativo; freestanding richiede una decisione separata.
I criteri si possono aggiornare con una decisione successiva motivata.

## Fonti
- https://rustc-dev-guide.rust-lang.org/building/bootstrapping/what-bootstrapping-does.html
- https://go.dev/doc/install/source
- https://gcc.gnu.org/install/build.html
