# Stato del progetto (`docs/STATE.md`)

- **Progetto / Architettura:** VoidOS — x86-64 UEFI, C11 + Rust `1.98.1` (`--edition=2024`, `no_std`) + Assembly x64, MSVC + Meson `1.12.1` + Ninja + QEMU/OVMF.
- **Ore settimanali disponibili:** da definire con l'utente.
- **Branch attivo / Commit di rollback:** `main` (`d1470f6c`).
- **Contatore revisione di rotta (ogni 5 task):** `2/5` (Fetta 3 Task 1 + Task 2 complete).

## Task completati recenti
- `4e0b6539` + `2fdad923` — Generatore Rust `qemu_runner usb-image` (64 MiB GPT+ESP FAT32) + supporto partizioni GPT nel VFS FAT32 + boot reale da sola chiavetta USB in QEMU.
- `ec76c7d4` + `49ec27fc` + `7b8ba6c4` — **Blocco A (Sicurezza critica kernel):** `syscall_has_cap_private` fail-closed, rimozione `process_die()` da Ring 3, quote SHM (`64/PID`) e `spawn` (`16/PID`), open VFS atomico, fix race SMP (`PROCESS_PLAN`, `manager_held_pages`, `reap` prima del free, `heap_grow_lock`), fail-closed RNG, reaper `SYN_RCVD` + `RxBuf` ritardato in `tcp.c`, blocco `..`/`.` e `unlink` su FD aperto in VFS.
- `1aa78a18` — **Blocco B (Moduli standalone):** `bridge` health reale via `x86_process_query`, recover durante GUI, reap zombie; `integrity` bloccato post-seal su `init()`, `InProgress` anti-TOCTOU, ACL anti-`IGNORE` su `ESSENTIAL`, reset `RecoverCount`, `DroppedEvents`, check reali `vfs`/`net`; `manager/lifecycle` bloccato post-seal su `init()`, validazione flag, skip figli di padre fallito, propagazione errori `StopFn`, `kernel_vfs_sync()` pre-idle in shutdown.
- `6f0f46c7` + `2f704545` + `3d802bff` — **Blocco C (Pulizia repository e debito strutturale):** rimosse cartelle vuote; creati `docs/STATE.md` e `docs/debt.md`; divisi `kernel/vfs/write.c` e `arch/x86/kernel/process/gui.c` sotto 1000 righe; audit completo `KERNEL_TEST_*` (`D-011`).
- `02462397` + Task 3 — **Consolidamento completo `lib/` e `lib/security/`:** crate `void_security` unificato `no_std` panic-free in `lib/security/rust/` (zero `#[path]` in `csprng.rs`, `crc32.rs` IEEE 802.3 integrato in `fat.rs` GPT), fix overflow `os_bitmap_next` e `waste_private` + guardie NULL in `copy.h`, **tutte** le suite host di `lib/` (17 suite tra `lib/security/`, `containers`, `geometry`, `memory`, `firmware`, `vfs`, `csprng`) collegate a `test/meson.build` e CI; chiusi `D-007`, `D-009`, `D-010`.

- `36ac84b8` + `800f2d76` + Task 3/4 — **Fetta 1 (Basi C++17 / `libc` / `mmap`):** VMA dinamica per-processo + `SYS_MMAP`/`SYS_MUNMAP`/`SYS_MPROTECT` (W^X rigoroso, flush PCID, zero leak fisici), `userspace/libc/` C11 + `crt0.S` + `malloc` su `mmap` + `cxx_runtime.cpp` (C++17 `.init_array`, `new`/`delete`, `__cxa_atexit`), primo binario C++17 reale (`user-cpp-probe.elf`) compilato con Clang/LLD ed eseguito in Ring 3 su `ordinary` (`CPP17_RING3_OK` + `KERNEL_VFS_EXEC_OK` 3/3 boot SMP).

- `b8bab79d` + `884b55d8` + Task 3 — **Blocco B+C (`userspace/libc` POSIX + mini-SDK C++17 GUI):** aggiunti `errno.h`, `time.h` (`clock_gettime`), `stdio.h` (`vsnprintf`/`snprintf`/`printf`/`puts`), `sys/stat.h` (`mkdir`/`rmdir`/`unlink`/`rename`) + test host ASan `userspace_libc_stdio_host`; aggiunto `voidos/gui.hpp` + `gui.cpp` (`Surface` RAII SHM, `Canvas` con clipping/alpha/rounded rect, `DisplayInfo`, `InputEvent`); pulito il build C++ con `scripts/tooling/cpp_userspace.py`; verificato tutto end-to-end in Ring 3 (`USER: CPP17_RING3_OK (1280x720)` + `KERNEL_VFS_EXEC_OK` 3/3 boot SMP).

- `98806fe4` + `41810456` + `d1470f6c` — **Fetta 2 (`futex` + `poll` + thread utente SMP + TLS `MSR_FS_BASE` + `pthread`):** coda `futex` isolata per CR3, `SYS_FUTEX_WAIT`/`WAKE`, `SYS_POLL`, `SYS_THREAD_CREATE`, `SYS_SET_FS_BASE`, `KERNEL_PROC_FLAG_THREAD` (stesso spazio CR3, zero escalation, teardown sicuro `SharedAddressSpace`), `userspace/libc/pthread.c` (`pthread_create`/`join`, `pthread_mutex` su `futex`, `pthread_cond`), `malloc.c` thread-safe; verificati 2 thread C++17 reali in Ring 3 su 3/3 boot QEMU SMP (`USER: CPP17_RING3_OK (1280x720, mt=500)` + `KERNEL_VFS_EXEC_OK`, 0 leak).

- `f4f0fa60` + Task 2 — **Fetta 3 (POSIX `pipe`/`stat`/`getpid`/`dirent.h` + C++17 RTTI reale `-frtti`):** aggiunti `kernel/process/pipe.{h,c}` (tabella dinamica fino a 256 slot, ring buffer 4 KiB, `POLLIN`/`POLLOUT`/`POLLHUP`/`POLLERR`), `SYS_PIPE=52`, `SYS_STAT=53`, `SYS_GETPID=54`, `dirent.h`/`dirent.c`, `process_pipe_host` (ASan PASS); implementato Itanium C++ ABI §2.9 RTTI (`userspace/libc/include/typeinfo`, `userspace/libc/cxx_rtti.cpp`: `typeid`, `__dynamic_cast` SI + MI cross-cast), `__cxa_guard` thread-safe, `.eh_frame` conservato in `link-cpp.ld`; verificato tutto in Ring 3 su 3/3 boot QEMU SMP (`USER: CPP17_RING3_OK (1280x720, mt=500, pid=6, rtti=1)` + `KERNEL_VFS_EXEC_OK`, 0 leak).

## Task corrente
- **Fetta 3 — Task 3 (da approvare):** eccezioni C++ (`try`/`catch` via DWARF `.eh_frame`) + STL base (`libc++` / header C++17), oppure push locale di tutti i 10 commit accumulati per verifica CI su GitHub.

## Decisioni recenti
- Focus esclusivo su `Blocco A -> Blocco B -> Blocco C` prima di aprire nuovi fronti o hardware fisico.
- Subito dopo Blocco C: pulizia/test CI di `lib/security/` e consolidamento pre-hardware (blitter GOP SSE2, VT-d IOMMU in QEMU, `boot.cfg` SAFE mode, reboot/poweroff ACPI).

## Problemi aperti e limiti noti
- Vedi `docs/debt.md` per l'elenco strutturato di tutto il debito tecnico aperto e le condizioni di rientro.
- Non ancora provato su hardware fisico reale.
