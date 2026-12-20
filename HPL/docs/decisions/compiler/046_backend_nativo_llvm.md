# 046: backend nativo LLVM (prima fase)

## Stato e contesto
2026-12-16: decisione approvata dall'utente dopo il completamento di struct ([044](../memory/044_struct_e_array_scelte.md)) e array ([045](../composite_types/045_array_lunghezza_fissa.md)).
Obiettivo: introdurre `hplc build` per generare eseguibili nativi veloci dalla CFG verificata.

## Problema, beneficiari, costo, reversibilità
Risolve: oggi HPL gira solo tramite interpreti (`run`, `run-ir`, CFG). Serve a chi vuole eseguibili nativi veloci e, in futuro, target freestanding/OS e self-hosting.
Costo: nuovo modulo `src/code_generator/` (traduzione CFG -> LLVM IR `.ll`), comando CLI `hplc build`, test differenziali nativo contro `run-ir`.
Reversibilità: alta — il backend lavora sul contratto della CFG verificata; in futuro si può collegare `libLLVM` via `inkwell` o aggiungere altri backend senza cambiare front-end o IR.

## Riferimenti studiati
- LLVM / Inkwell (`llvm.org`, `inkwell` su GitHub): ottimizzazioni di livello C/C++/Rust, target x86_64/ARM/RISC-V/freestanding/WebAssembly; su Windows `llvm-sys` richiede build o pacchetto C++ LLVM dedicato (senza spazi nel percorso) e crate esterni.
- Cranelift (`cranelift.dev`, `docs.rs/cranelift-codegen`, `cranelift-object`): scritto in Rust, compilazione rapida, x86_64 e freestanding (`x86_64-unknown-none`), ma richiede ~50+ crate esterni e ottimizzazioni meno spinte di LLVM.
- Generazione di C (Nim, V): zero dipendenze e alta portabilità, ma espone al rischio di UB del C sull'overflow con segno e offre meno controllo diretto su ABI e intrinsic.

## Scelta approvata (B3: LLVM)
- Backend scelto: **LLVM**.
- **Strategia concreta della prima fase**: `src/code_generator/` genera **LLVM IR testuale (`.ll`)** con puntatori opachi e intrinsic di overflow controllato (`@llvm.{s,u}{add,sub,mul}.with.overflow.*`, zero UB) direttamente dalla CFG verificata, e `hplc build` invoca **`clang -O2`** (LLVM 23.1.5 già presente su Windows) per produrre l'eseguibile nativo `.exe`.
- Motivo: vero backend LLVM (`-O2`, intrinsic nativi, target LLVM) **subito funzionante** con **zero dipendenze Cargo** e senza compilare 15-30 GB di LLVM C++ su Windows; `inkwell` resta un'estensione opzionale futura quando servirà compilare senza `clang` esterno.

## Fasi di implementazione
1. Decisione 046 e documentazione `docs/compiler/code_generator/overview.md` (fatto).
2. Generatore LLVM IR (`.ll`) per il nucleo: `bool`, interi (`u8..u64`), `string` letterali, globali, funzioni, ricorsione, cicli, `if`, `&&`/`||`, aritmetica/conversioni controllate, `print` (fatto).
3. Comando `hplc build [--emit-llvm] [-o <percorso>] <file>` + test differenziali `.exe` contro `run-ir` (fatto).
4. Estensione del backend LLVM a `struct` copiabili, `array` a lunghezza fissa e prestiti `&`/`&let` + benchmark nativo `native_throughput` (fatto).
5. Estensione a `buffer`, `getline`, `getline(&let x)` e `parse_*` tramite piccolo runtime C compilato con `clang -O2` insieme al `.ll`, con `hpl_buffer_free` deterministico e azzeramento dopo `MoveBinding` (fatto — anche `examples/showcase/full_language_tour.hpl` compila in `.exe` nativo e recupera la quota `1 MiB`).
6. Futuro: target `freestanding`/`wasm32` e opzionale collegamento diretto a `libLLVM` via `inkwell`.
