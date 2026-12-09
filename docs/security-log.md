# Security Log (`docs/security-log.md`)

## 2026-12-09 — Task A1: Hardening syscall Ring 3 -> Ring 0 e quote anti-DoS
- **Area:** Syscall (`syscall.c`), GUI SHM (`kernel/gui/gui.c`), VFS open (`kernel/vfs/write.c`).
- **Rischi identificati:** `syscall_has_cap_private()` fail-open se `!cpu->Table`; `process_die()` in `sys_write`/`sys_recv` (panic kernel attivabile da Ring 3); `sys_list_dir` senza check overflow `buf_ptr + buf_len`; `sys_open` con check `MaxOpenFiles` fuori lock VFS (TOCTOU); nessuna quota per-PID su SHM (OOM fisico) e `sys_spawn` (fork-bomb).
- **Mitigazioni applicate:** `syscall_has_cap_private()` reso fail-closed; sostituiti i `process_die()` di `sys_write`/`sys_recv` con `RESULT_UNKNOWN`; `sys_list_dir` usa `copy_range_chunked_private()` con check overflow; aggiunto `kernel_vfs_open_bounded()` con verifica `MaxOpenFiles` sotto lock VFS; aggiunta quota `KERNEL_GUI_MAX_SHM_PER_PID = 64U` sotto lock GUI e cap di 16 figli diretti per PID in `sys_spawn`.
- **Test eseguiti:** `gui_host` (ASan, incluso test negativo `test_shm_per_pid_quota`) PASS; `vfs_fat_host` (ASan) PASS; build `kernel.elf` 0 warning; 3/3 boot QEMU SMP (`--ordinary-shell --smp 4`) PASS.
- **Limiti residui:** `sys_sys_info`/`sys_net_info`/`gpu_info` restano accessibili senza capability dedicata per compatibilità con `sysmon`/shell; non provato su hardware fisico.

## 2026-12-09 — Task A2: Race SMP su process manager / heap grow e fail-closed entropia
- **Area:** Process manager (`image.c`, `manager.c`), Heap x86 (`binding.c`).
- **Rischi identificati:** `static PROCESS_PLAN plan` condiviso senza lock (data race SMP); `manager_held_pages` aggiornato senza lock e `x86_process_reap()` che liberava `arch` prima di rimuovere il PID dalla tabella (finestra UAF su SMP); `x86_heap_grow_private()` senza spinlock SMP su `ExtraData`/PDE/PTE; fallimento `kernel_random_u64()` ignorato silenziosamente in `image.c` (ASLR=0) e `binding.c` (heap senza canary/randomizzazione).
- **Mitigazioni applicate:** `PROCESS_PLAN` allocato su heap per singola chiamata; spinlock atomico `manager_holdings_lock` attorno a `manager_held_pages`; `kernel_process_reap()` eseguito prima del rilascio di `arch`/`Slot`; spinlock atomico `heap_grow_lock` in `x86_heap_grow_private()`; fail-closed su fallimento RNG in `image.c` e `binding.c`.
- **Test eseguiti:** build `kernel.elf` 0 warning; 10/10 boot consecutivi QEMU SMP (`--ordinary-shell --smp 4`) PASS.
- **Limiti residui:** KPTI parziale (`SLOT_IMAGE` mappato in `UserRoot`) e guard page sullo stack syscall restano debito aperto (interventi ABI separati); non provato su hardware fisico.

## 2026-12-09 — Task A3: Mitigazione SYN flood TCP e VFS traversal / FD unlink TOCTOU
- **Area:** Stack TCP (`kernel/net/tcp.c`), VFS (`kernel/vfs/vfs.c`, `kernel/vfs/write.c`).
- **Rischi identificati:** SYN flood DoS permanente su `LISTEN` (allocazione immediata di 8 KiB `RxBuf` per SYN senza reaper su `SYN_RCVD`); path traversal `..`/`.` non bloccato in `vfs_resolve_path_private()` (bypass del controllo anti-ciclo in `rename()`); `kernel_vfs_unlink()` che liberava cluster mentre un altro processo teneva un FD aperto (TOCTOU path-swap).
- **Mitigazioni applicate:** `knet_tcp_reap_time_wait_internal()` esteso al reaping automatico degli slot `SYN_RCVD` scaduti e allocazione di `RxBuf` (8 KiB) ritardata al completamento handshake (`ESTABLISHED`); rigetto esplicito di `.` e `..` in `vfs_resolve_path_private()`; `kernel_vfs_unlink()` rifiuta l'eliminazione se esiste un FD aperto sullo stesso percorso.
- **Test eseguiti:** `net_host` (ASan) PASS; `vfs_fat_host` (ASan, inclusi test negativi su `..`/`.` e `unlink` con FD aperto) PASS; build `kernel.elf` 0 warning; 3/3 boot QEMU SMP (`--ordinary-shell --smp 4`).
- **Limiti residui:** non introdotto SYN cookie crittografico (rimane backlog limitato ma ora autoripulente e senza allocazione `RxBuf` pre-handshake); Challenge ACK rate-limit e quota spazio disco `FS_WRITE` restano debito aperto.
