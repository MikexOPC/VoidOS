# Stato del progetto (`docs/STATE.md`)

- **Progetto / Architettura:** VoidOS — x86-64 UEFI, C11 + Rust `1.98.1` (`--edition=2024`, `no_std`) + Assembly x64, MSVC + Meson `1.12.1` + Ninja + QEMU/OVMF.
- **Ore settimanali disponibili:** da definire con l'utente.
- **Branch attivo / Commit di rollback:** `main` (`e4abca86`).
- **Contatore revisione di rotta (ogni 5 task):** `2/5` (Chiusa verifica SHA-256 `kernel.elf` e `boot.cfg` SAFE mode nel bootloader UEFI).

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

- `4c04ede9` + `aca07867` — **Chiusura lacune POSIX (`socket`, `signal`, `locale`, `dlfcn`):** aggiunti `<sys/socket.h>`, `<netinet/in.h>`, `<arpa/inet.h>`, `<netdb.h>`, `userspace/libc/sys/net.c` (`socket`/`bind`/`listen`/`accept`/`connect`/`send`/`recv`/`getaddrinfo`/`inet_pton`/`inet_ntop` sopra `SYS_NET_*`), `<signal.h>`, `<locale.h>`, `<dlfcn.h>` statico (`userspace/libc/sys/posix_ext.c`); verificato tutto live in Ring 3 su 3/3 boot QEMU SMP (`USER: CPP17_RING3_OK (1280x720, mt=500, pid=6, rtti=1, stl=2, eh=2, bpoll=1, fdops=1, tls=1, qt60=3)` + `KERNEL_VFS_EXEC_OK`, 0 leak).

- `e649ec1a` + `1a9658b0` + `316583f5` + `4e647fd5` — **Chiusura Sicurezza Kernel 1 (`D-002`, `D-005`, `D-003`) + CI verde (`#48885780446`, 14/14 step `success`):** pool kstack syscall per-processo dedicato su `X86_LAYOUT_KSTACK_SLOT` (490) con guard page inferiore/superiore `P=0` (stride 8 pagine, fino a 1024 kstack, `KERNEL_HOLDING`, audit in `audit.c`, riconosciuto in `inventory.c`); policy/canary/puntatori di `integrity/` e `manager/lifecycle/` isolati su pagine 4 KiB dedicate e mappati Read-Only (`PTE.R/W=0`, `CR0.WP=1`) al `seal()` (`integrity_host` + `lifecycle_host` ASan PASS); capability dedicata `KERNEL_BUDGET_FLAG_SYSINFO` (64) fail-closed su `sys_sys_info`/`sys_net_info`/`x86_gui_sys_gpu_info` (`process_table_host` ASan PASS); verificato 10/10 boot QEMU SMP e CI GitHub Actions verde.

- `bc7a6852` + `85a473a9` — **Chiusura Rete e `bridge/` (`D-004`, `D-006`):** aggiunti SYN cookie crittografici SipHash-2-4 stateless su saturazione backlog (RFC 4987 §3.6), rate-limit Challenge ACK (100/s, RFC 5961 §10) e ICMP Echo Reply (50/s, RFC 4443 §2.4), quota disco per-PID `FS_WRITE` (16 MiB default, `KERNEL_STORAGE_ERR_NOSPC`) in `kernel/vfs/` (`net_host` + `vfs_fat_host` ASan PASS, 0 leak); migrato `bridge/` ai crate Cargo `void_bridge_protocol` (`bridge/api/rust/`) e `user_bridge` (`bridge/service/rust/`), zero `#[path]`, framing v2 da 8 byte (`"VB"` + versione + op/status + `seq` u32 LE), `bridge_protocol_rust` collegato a `test/meson.build` e CI, aggiornati `bridge.c` e `worker.rs`; verificato 3/3 boot QEMU SMP PASS.

- `5c98e872` — **Chiusura KPTI reale (`D-001`) + CI verde (`#48893687632`, 14/14 step `success`):** creata sezione RX dedicata `.kpti` (`transition.asm`, `terminal.asm`, `interrupt.asm`, `image.rs`), switch stack/CR3 sicuro in `x86_process_copy` e `fault_kernel`, shadow page table minime condivise in `arch/x86/kernel/process/kpti.c` (`UserRoot` mappa solo 99/683 pagine di `SLOT_IMAGE` + stack syscall/IST BSP e metadata/syscall/IST AP); verificato `KERNEL_KPTI_FULL_OK` su **10/10 boot QEMU SMP consecutivi PASS** e CI GitHub Actions verde.

- Task Bootloader UEFI — **Verifica crittografica SHA-256 di `kernel.elf` + `boot.cfg` SAFE mode:** implementato `arch/x86/boot/uefi/storage/rust/boot_verify.rs` (`no_std`, zero `memcpy`, FIPS 180-4 SHA-256 con confronto constant-time + parser `boot.cfg` `ordinary`/`safe`/`max_weight`), collegato a `kernel_file.c`, `entry.c`, `build.ps1`, `test/meson.build` (`uefi_boot_verify_rust`) e `scripts/tooling/qemu-runner/rust/vm/machine.rs` (scrive `EFI/BOOT/kernel.sha256` e `EFI/BOOT/boot.cfg` in ogni ESP); verificata l'intera suite UEFI (`BOOTX64.EFI` 111616 byte) e **3/3 boot QEMU SMP PASS** con `[  OK  ] KERNEL_SHA256_VERIFIED`, `[  OK  ] BOOT_CFG_ORDINARY_MODE`, `[  OK  ] LIFECYCLE_HANDOFF_READY`.

## Task corrente
- **4.7 PARZIALE** (15 dicembre 2026, modifiche locali su `a698a6c1`).
  Completamento AP, rollback per nodo e supervisione del BSP durante
  l'avvio dei servizi. Superati 87 test host. Su ELF `EFFE45B4...` superati
  15 boot e stress SMP 4 di 3+3 minuti con 11484 pagine libere costanti.
  Stallo BSP verificato su host con IPI e tempo simulati. Senza AP manca
  il supervisore indipendente. CI di `5bba6125` fallita al link UEFI.
  Correzione verificata localmente, da riprovare in CI.
  Vedi [validazione](validation/consolidamento.md#supervisione-bsp-durante-la-47).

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

## HPL Stage 0 in Ring 3 (23 dicembre 2026) - parziale

- QEMU TCG SMP 4, disco separato, 3/3 con C++, HPL e shell. Kernel SHA-256
  595020f42821570057b16879a6dfaec8eace9a57e9fb2d0dfbda47efd2f0f960.
  Log in `kernel/build/hpl/text-tools/boot-{1,2,3}/serial.log`.
- HPL_STD_OK conferma 25 funzioni in sette moduli HPL portabili sotto HPL/std/.
  Stage 0 risolve std/ anche da moduli annidati con HPL_STD_ROOT assoluta.
  Il builder la imposta senza copiare i sorgenti. Test moduli 56 + 1 unitario
  passati. Prova junction Windows bloccata da accesso negato a mklink /J.
- hplwc.elf in sola lettura, 4 processi per boot. Due file contati (10 e
  4356 byte), percorso assente (exit 2) e binario con NUL (exit 1).
  Il runner confronta i risultati con Python. Input IPC da init, nessun comando
  shell installato. run e run-ir superano 108 confronti ciascuno su 16 stringhe.
  Nessuna misura temporale.
- Dopo C++, init avvia /bin/hpl.elf se presente. Tre processi senza scrittura VFS
  devono terminare con codice 1 per UTF-8 non valido, overflow signed e lettura
  di un file mancante. Solo la prova positiva riceve il permesso di scrittura.
  Esegue 2048 cicli con buffer da 8192 byte, stringhe condivise e crescita di lista.
  La probe controlla struct, liste, somma checked, buffer, UTF-8, parsing interi,
  conversione da double, argc/argv e getline via IPC, rifiuto sys_exec, lettura ELF e scrittura/rilettura
  di /hpltest.tmp. Init rimuove il file dopo il successo. Usare un disco di prova pulito.
- Il compositor in verifica avvia /bin/hplui.elf se presente. Prima del present verifica
  superficie 320x200, 24000 pixel blu e almeno 20 pixel verdi dei glifi Cascadia Mono
  (/bin/default.ttf). Marker HPL_RING3_OK, HPL_TTF_PIXELS_OK e HPL_UI_PRESENT_OK.
- Avvio console con spawn_connected: primo pacchetto da 1 a 128 byte con argomenti
  terminati da NUL (argv[0] non vuoto), poi input a pacchetti. Test con due argomenti
  e due righe, CRLF a cavallo dei messaggi. Senza IPC resta SYS_CONSOLE_READ.
- Input generato dal compositor: due pressioni consecutive senza rilascio producono
  un solo HPL_CLICK 1. Dopo il rilascio la UI Stage 0 sostituisce la superficie con
  quattro volte per processo. Il compositor verifica dimensioni, cambio SHM e pixel
  dopo ogni resize. Sei avvii per boot: perdita del peer (exit 1), cinque chiusure via
  CLOSE (exit 0). Ultimo frame 400x260 presentato prima del ritorno alla shell.
- --check-abi confronta tipi LLVM di ritorno e parametri (32 console, 42 con UI).
  File test/userspace/libc/file_test.c: 600 errori parziali simulati con retry di fflush.
- --measure-heap collega un osservatore di test agli ELF HPL. Nei 3 boot il kernel
  di produzione ha eseguito 6144 iterazioni console e 18 avvii UI con 72 resize.
  Nei 27 ritorni da main (3 probe, 9 hplwc, 15 UI) 24924 allocazioni e altrettante
  liberazioni, zero byte vivi e zero errori di unmap. Una slab da 65536 byte resta
  mappata per riuso fino a fine processo. Il picco include la calibrazione iniziale.
  Exit anticipati esclusi dal conteggio interno. A ogni chiusura UI, inclusa perdita
  del peer, risorse globali invariate rispetto a prima della prima finestra HPL:
  7440 pagine fisiche libere, 8043 pagine heap kernel libere, 3 processi e 1 canale.
  Stress host allocatore 200000 operazioni. Nessuna prova continua di 30 minuti.
- I builder C++ e HPL condividono i percorsi libc/include, posix e runtime
  e aggiungono c++ solo ai sorgenti C++. I nomi pubblici degli header restano
  invariati. Dopo lo spostamento dei 22 header, test host STL e unwind superati.
- Da radice, con Python 3.12, hplc Stage 0, ELF di produzione aggiornati e un boot
  ordinary-shell come modello (sostituire TEMPLATE e usare una destinazione nuova):
  ```
  python scripts/tooling/hpl_userspace.py . kernel/build/hpl userspace/hpl/probe.hpl kernel/build/hpl/user-hpl.elf --check-abi --measure-heap
  python scripts/tooling/hpl_userspace.py . kernel/build/hpl userspace/hpl/smoke.hpl kernel/build/hpl/user-hplui.elf --ui --check-abi --measure-heap
  python scripts/tooling/hpl_userspace.py . kernel/build/hpl userspace/apps/hplwc.hpl kernel/build/hpl/user-hplwc.elf --text-files-only --check-abi --measure-heap
  python scripts/tooling/hpl_boot.py TEMPLATE kernel/build/meson-kernel kernel/build/hpl kernel/build/hpl/nuova-verifica --measure-heap --wc
  ```
- Disco ordinario invariato. Restano da verificare console diretta con permesso
  CONSOLE, mouse e tastiera reali, resa visiva e PC fisico. Il resize automatico
  riguarda solo le superfici gestite da Stage 0. I client diretti conservano il
  puntatore ricevuto da hpl_platform_open e le dimensioni iniziali.
