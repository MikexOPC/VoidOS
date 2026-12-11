# Stato del progetto (`docs/STATE.md`)

- **Progetto / Architettura:** VoidOS — x86-64 UEFI, C11 + Rust `1.98.1` (`--edition=2024`, `no_std`) + Assembly x64, MSVC + Meson `1.12.1` + Ninja + QEMU/OVMF.
- **Ore settimanali disponibili:** da definire con l'utente.
- **Branch attivo / Commit di rollback:** `main` (`e4abca86`).
- **Contatore revisione di rotta (ogni 5 task):** `4/5` (completate tutte e 4 le task del blocco 50–60% Qt6+QML).

## Task completati recenti
- `4e0b6539` + `2fdad923` — Generatore Rust `qemu_runner usb-image` (64 MiB GPT+ESP FAT32) + supporto partizioni GPT nel VFS FAT32 + boot reale da sola chiavetta USB in QEMU.
- `ec76c7d4` + `49ec27fc` + `7b8ba6c4` — **Blocco A (Sicurezza critica kernel):** `syscall_has_cap_private` fail-closed, rimozione `process_die()` da Ring 3, quote SHM (`64/PID`) e `spawn` (`16/PID`), open VFS atomico, fix race SMP (`PROCESS_PLAN`, `manager_held_pages`, `reap` prima del free, `heap_grow_lock`), fail-closed RNG, reaper `SYN_RCVD` + `RxBuf` ritardato in `tcp.c`, blocco `..`/`.` e `unlink` su FD aperto in VFS.
- `1aa78a18` — **Blocco B (Moduli standalone):** `bridge` health reale via `x86_process_query`, recover durante GUI, reap zombie; `integrity` bloccato post-seal su `init()`, `InProgress` anti-TOCTOU, ACL anti-`IGNORE` su `ESSENTIAL`, reset `RecoverCount`, `DroppedEvents`, check reali `vfs`/`net`; `manager/lifecycle` bloccato post-seal su `init()`, validazione flag, skip figli di padre fallito, propagazione errori `StopFn`, `kernel_vfs_sync()` pre-idle in shutdown.
- `6f0f46c7` + `2f704545` + `3d802bff` — **Blocco C (Pulizia repository e debito strutturale):** rimosse cartelle vuote; creati `docs/STATE.md` e `docs/debt.md`; divisi `kernel/vfs/write.c` e `arch/x86/kernel/process/gui.c` sotto 1000 righe; audit completo `KERNEL_TEST_*` (`D-011`).
- `02462397` + Task 3 — **Consolidamento completo `lib/` e `lib/security/`:** crate `void_security` unificato `no_std` panic-free in `lib/security/rust/` (zero `#[path]` in `csprng.rs`, `crc32.rs` IEEE 802.3 integrato in `fat.rs` GPT), fix overflow `os_bitmap_next` e `waste_private` + guardie NULL in `copy.h`, **tutte** le suite host di `lib/` (17 suite tra `lib/security/`, `containers`, `geometry`, `memory`, `firmware`, `vfs`, `csprng`) collegate a `test/meson.build` e CI; chiusi `D-007`, `D-009`, `D-010`.

- `36ac84b8` + `800f2d76` + Task 3/4 — **Fetta 1 (Basi C++17 / `libc` / `mmap`):** VMA dinamica per-processo + `SYS_MMAP`/`SYS_MUNMAP`/`SYS_MPROTECT` (W^X rigoroso, flush PCID, zero leak fisici), `userspace/libc/` C11 + `crt0.S` + `malloc` su `mmap` + `cxx_runtime.cpp` (C++17 `.init_array`, `new`/`delete`, `__cxa_atexit`), primo binario C++17 reale (`user-cpp-probe.elf`) compilato con Clang/LLD ed eseguito in Ring 3 su `ordinary` (`CPP17_RING3_OK` + `KERNEL_VFS_EXEC_OK` 3/3 boot SMP).

- `b8bab79d` + `884b55d8` + Task 3 — **Blocco B+C (`userspace/libc` POSIX + mini-SDK C++17 GUI):** aggiunti `errno.h`, `time.h` (`clock_gettime`), `stdio.h` (`vsnprintf`/`snprintf`/`printf`/`puts`), `sys/stat.h` (`mkdir`/`rmdir`/`unlink`/`rename`) + test host ASan `userspace_libc_stdio_host`; aggiunto `voidos/gui.hpp` + `gui.cpp` (`Surface` RAII SHM, `Canvas` con clipping/alpha/rounded rect, `DisplayInfo`, `InputEvent`); pulito il build C++ con `scripts/tooling/cpp_userspace.py`; verificato tutto end-to-end in Ring 3 (`USER: CPP17_RING3_OK (1280x720)` + `KERNEL_VFS_EXEC_OK` 3/3 boot SMP).

- `98806fe4` + `41810456` + `d1470f6c` — **Fetta 2 (`futex` + `poll` + thread utente SMP + TLS `MSR_FS_BASE` + `pthread`):** coda `futex` isolata per CR3, `SYS_FUTEX_WAIT`/`WAKE`, `SYS_POLL`, `SYS_THREAD_CREATE`, `SYS_SET_FS_BASE`, `KERNEL_PROC_FLAG_THREAD` (stesso spazio CR3, zero escalation, teardown sicuro `SharedAddressSpace`), `userspace/libc/pthread.c` (`pthread_create`/`join`, `pthread_mutex` su `futex`, `pthread_cond`), `malloc.c` thread-safe; verificati 2 thread C++17 reali in Ring 3 su 3/3 boot QEMU SMP (`USER: CPP17_RING3_OK (1280x720, mt=500)` + `KERNEL_VFS_EXEC_OK`, 0 leak).

- `f4f0fa60` + `c8afa8a6` + `b6b0acf0` + Task 3.2 — **Fetta 3 (POSIX `pipe`/`stat`/`getpid`/`dirent.h` + C++17 RTTI reale `-frtti` + mini-STL C++17 freestanding):** aggiunti `kernel/process/pipe.{h,c}`, `SYS_PIPE=52`, `SYS_STAT=53`, `SYS_GETPID=54`, `dirent.h`/`dirent.c`, `process_pipe_host` (ASan); implementato Itanium C++ ABI §2.9 RTTI (`typeinfo`, `cxx_rtti.cpp`), `__cxa_guard` thread-safe, `.eh_frame` in `link-cpp.ld`; aggiunti header STL C++17 freestanding (`<utility>`, `<new>`, `<memory>`, `<vector>`, `<string>`, `<functional>`, `<atomic>`, `<mutex>`) + `userspace_libc_stl_host` (ASan); verificato tutto in Ring 3 su 3/3 boot QEMU SMP (`USER: CPP17_RING3_OK (1280x720, mt=500, pid=6, rtti=1, stl=1)` + `KERNEL_VFS_EXEC_OK`, 0 leak).

- `bb7e6659` + `7daf9347` + `d6ea6259` + `9c32adaf` + fix TLS/ABI — **Chiusura C++17 completo (STL + Eccezioni DWARF `-fexceptions` + TLS/ABI hardening):** aggiunti `<algorithm>`, `<unordered_map>`, `<thread>`, `<condition_variable>`, unwinder DWARF `.eh_frame` x86-64 (`userspace_libc_unwind_host` ASan), ABI eccezioni Itanium (`<exception>`, `cxx_eh.cpp`); spostati `errno` ed `EhStack` in TLS per-thread (anche sul main thread via `__voidc_tls_init_main`), resa dinamica la tabella `thread_slots` in `pthread.c`, preservato `errno` in `pthread_mutex_lock`/`pthread_cond_wait` e fissato l'allineamento stack System V AMD64 §3.2.2 con `__voidc_thread_entry` in `crt0.S`; verificato tutto live in Ring 3 su 3/3 boot QEMU SMP con 40 eccezioni concorrenti + 80 distruttori RAII (`USER: CPP17_RING3_OK (1280x720, mt=500, pid=6, rtti=1, stl=2, eh=2)` + `KERNEL_VFS_EXEC_OK`, 0 leak).

- `c59f051a` + `9a4dc716` + `8907390a` + Task 4 — **Blocco 50–60% Qt6 + QML (Kernel + ELF `PT_TLS` + POSIX `FILE*` + `libm`):** aggiunti `SYS_SLEEP_MS=55` (`nanosleep`/`usleep`/`sleep` bloccanti), `SYS_CLOCK_REALTIME=56` (RTC Unix epoch), `SYS_POLL` bloccante con sveglia su `PipeGen`, `SYS_LSEEK=57`, `SYS_FSTAT=58`, `SYS_DUP=59`, `SYS_FCNTL=60` (`O_NONBLOCK`), `PT_TLS=7` validato nel parser ELF Rust del kernel + TLS Variant II (`.tdata`/`.tbss`, `thread_local` C++17 nativo su main e worker thread), `FILE*` buffered I/O (`core/file.c`), `libm` (`math.h`, `core/math.c`, `userspace_libc_math_host` ASan `< 1e-12`), `getenv`/`setenv`/`unsetenv`/`getcwd`/`chdir` (`sys/env.c`); verificato tutto live in Ring 3 su 3/3 boot QEMU SMP (`USER: CPP17_RING3_OK (1280x720, mt=500, pid=6, rtti=1, stl=2, eh=2, bpoll=1, fdops=1, tls=1, qt60=1)` + `KERNEL_VFS_EXEC_OK`, 0 leak).

## Task corrente
- **Nessuno (13 commit locali pronti per push e verifica CI su GitHub; obiettivo 50–60% Qt6+QML chiuso).** Prossimo passo consigliato: `git push origin main` + verifica CI verde, poi passare alla roadmap salvata (Sicurezza `D-002`/`D-001`/`D-005` + Bootloader UEFI + Kernel operativo) oppure iniziare l'adattamento del prototipo GUI.

## Decisioni recenti
- Focus esclusivo su `Blocco A -> Blocco B -> Blocco C` prima di aprire nuovi fronti o hardware fisico.
- Subito dopo Blocco C: pulizia/test CI di `lib/security/` e consolidamento pre-hardware (blitter GOP SSE2, VT-d IOMMU in QEMU, `boot.cfg` SAFE mode, reboot/poweroff ACPI).

## Problemi aperti e limiti noti
- Vedi `docs/debt.md` per l'elenco strutturato di tutto il debito tecnico aperto e le condizioni di rientro.
- Non ancora provato su hardware fisico reale.

## Roadmap salvata (salti di qualità Kernel / Bootloader / Security)
1. **Sicurezza:** `D-002` (guard page kstack su `X86_HEAP_STACK_PD`), `D-001` (KPTI trampoline dedicato), `D-005` (pagine store `integrity`/`lifecycle` mappate RO dopo `seal()`), DMA isolation VT-d/IOMMU, entropia `RDRAND`/`RDSEED` verificata.
2. **Bootloader UEFI:** verifica crittografica hash/firma di `kernel.elf` prima di `ExitBootServices`, `boot.cfg` SAFE/Recovery mode, validazione tabelle ACPI (`DMAR`/`MCFG`/`FADT`).
3. **Kernel operativo:** `poll()` e wait davvero bloccanti (`sleep_queue` su pipe/socket/timer `nanosleep`/input), ereditarietà FD tra processi (`dup2`/pipe in `spawn`), blitter GOP SSE2+WC (`PAT`), ACPI poweroff/reboot + `kernel_vfs_sync()`, test su PC fisico reale.
4. **C++/Qt6 (quando si riprende):** `PT_TLS` nel loader ELF + `mlibc` (`sysdeps/voidos/`) + `libc++`/`libunwind` + `PCRE2`/`FreeType`/`HarfBuzz` + plugin QPA software su SHM.
