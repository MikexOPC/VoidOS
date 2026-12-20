# Generatore di codice (backend LLVM)

## Cosa fa
Traduce un `IntermediateProgram` e il suo `ControlFlowProgram` verificato in **LLVM IR testuale (`.ll`)**, e invoca `clang` (LLVM) per produrre un eseguibile nativo (`.exe`).

## Come funziona
- Flusso: `IntermediateProgram` + `ControlFlowProgram` -> `emit_llvm_ir(...)` -> file `.ll` -> `clang -O2` -> eseguibile nativo.
- Ogni blocco della CFG diventa un blocco base LLVM (`bb0:`, `bb1:`, ...).
- I binding locali e i temporanei usano `alloca` nel blocco di ingresso; le passate `-O2` di LLVM li promuovono a registri SSA.
- Aritmetica controllata: somma, sottrazione, moltiplicazione e negazione usano gli intrinsic `@llvm.{s,u}{add,sub,mul}.with.overflow.*`; divisione per zero, `MIN / -1`, overflow, conversioni fuori intervallo e codici di uscita di `main` fuori da `0..=255` chiamano `@hpl_trap` (uscita pulita con codice `1`, nessun UB).
- `struct` copiabili e `array` a lunghezza fissa sono rappresentati come tipi valore LLVM contigui (`%hpl.struct.<id>`, `[N x T]`), con prestiti `&` e `&let` tradotti in puntatori `ptr` (zero copie) e controllo indici a runtime (`0 <= i < N`) che chiama `@hpl_trap`.
- `buffer` (`buffer_new/len/get/set/copy`), `getline`, `getline(&let x)` e `parse_int`/`parse_*` usano un piccolo runtime C di supporto compilato insieme al `.ll` da `clang -O2`, con gli stessi controlli su indici, quota `1 MiB`, EOF e formato decimale rigoroso.
- I `buffer` (anche dentro struct non copiabili) vengono rilasciati deterministicamente con `hpl_buffer_free` su `LeaveScope`, sovrascrittura, iterazioni di ciclo, `Discard` e uscita da funzione, con azzeramento dopo `MoveBinding` per prevenire double-free e recuperare la quota `1 MiB`.
- Le `string` native usano `{ ptr data, ptr owner }` (`%hpl.string`): i letterali hanno `owner = null` (zero allocazioni), mentre le stringhe dinamiche di `getline()` usano reference counting (`hpl_string_retain` / `hpl_string_release`, quota `1 MiB`) con rilascio deterministico e senza GC.
- `print` usa il piano di formato verificato e chiama `printf` della libreria C.

## Cosa non fa ancora
Non supporta ancora target `freestanding` senza libc, WebAssembly (`wasm32`) né il collegamento diretto a `libLLVM` tramite `inkwell` (fasi future).
La scelta è documentata in [046](../../decisions/compiler/046_backend_nativo_llvm.md).
