# Security Log (`docs/security-log.md`)

## 2026-12-09 — Task A1: Hardening syscall Ring 3 -> Ring 0 e quote anti-DoS
- **Area:** Syscall (`syscall.c`), GUI SHM (`kernel/gui/gui.c`), VFS open (`kernel/vfs/write.c`).
- **Rischi identificati:** `syscall_has_cap_private()` fail-open se `!cpu->Table`; `process_die()` in `sys_write`/`sys_recv` (panic kernel attivabile da Ring 3); `sys_list_dir` senza check overflow `buf_ptr + buf_len`; `sys_open` con check `MaxOpenFiles` fuori lock VFS (TOCTOU); nessuna quota per-PID su SHM (OOM fisico) e `sys_spawn` (fork-bomb).
- **Mitigazioni applicate:** `syscall_has_cap_private()` reso fail-closed; sostituiti i `process_die()` di `sys_write`/`sys_recv` con `RESULT_UNKNOWN`; `sys_list_dir` usa `copy_range_chunked_private()` con check overflow; aggiunto `kernel_vfs_open_bounded()` con verifica `MaxOpenFiles` sotto lock VFS; aggiunta quota `KERNEL_GUI_MAX_SHM_PER_PID = 64U` sotto lock GUI e cap di 16 figli diretti per PID in `sys_spawn`.
- **Test eseguiti:** `gui_host` (ASan, incluso test negativo `test_shm_per_pid_quota`) PASS; `vfs_fat_host` (ASan) PASS; build `kernel.elf` 0 warning; 3/3 boot QEMU SMP (`--ordinary-shell --smp 4`) PASS.
- **Limiti residui:** `sys_sys_info`/`sys_net_info`/`gpu_info` restano accessibili senza capability dedicata per compatibilità con `sysmon`/shell; non provato su hardware fisico.
