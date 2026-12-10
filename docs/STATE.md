# Stato del progetto (`docs/STATE.md`)

- **Progetto / Architettura:** VoidOS — x86-64 UEFI, C11 + Rust `1.98.1` (`--edition=2024`, `no_std`) + Assembly x64, MSVC + Meson `1.12.1` + Ninja + QEMU/OVMF.
- **Ore settimanali disponibili:** da definire con l'utente.
- **Branch attivo / Commit di rollback:** `main` (`2f704545`).
- **Contatore revisione di rotta (ogni 5 task):** `5/5` (scatta la revisione di rotta prima del prossimo blocco).

## Task completati recenti
- `4e0b6539` + `2fdad923` — Generatore Rust `qemu_runner usb-image` (64 MiB GPT+ESP FAT32) + supporto partizioni GPT nel VFS FAT32 + boot reale da sola chiavetta USB in QEMU.
- `ec76c7d4` + `49ec27fc` + `7b8ba6c4` — **Blocco A (Sicurezza critica kernel):** `syscall_has_cap_private` fail-closed, rimozione `process_die()` da Ring 3, quote SHM (`64/PID`) e `spawn` (`16/PID`), open VFS atomico, fix race SMP (`PROCESS_PLAN`, `manager_held_pages`, `reap` prima del free, `heap_grow_lock`), fail-closed RNG, reaper `SYN_RCVD` + `RxBuf` ritardato in `tcp.c`, blocco `..`/`.` e `unlink` su FD aperto in VFS.
- `1aa78a18` — **Blocco B (Moduli standalone):** `bridge` health reale via `x86_process_query`, recover durante GUI, reap zombie; `integrity` bloccato post-seal su `init()`, `InProgress` anti-TOCTOU, ACL anti-`IGNORE` su `ESSENTIAL`, reset `RecoverCount`, `DroppedEvents`, check reali `vfs`/`net`; `manager/lifecycle` bloccato post-seal su `init()`, validazione flag, skip figli di padre fallito, propagazione errori `StopFn`, `kernel_vfs_sync()` pre-idle in shutdown.
- `6f0f46c7` + `2f704545` + C3 — **Blocco C (Pulizia repository e debito strutturale):** rimossa cartella vuota `arch/x86/kernel/cpu/percpu/service/assembly/entry`; creati `docs/STATE.md` e `docs/debt.md`; divisi `kernel/vfs/write.c` (1500 -> 913 righe + `dir.c` 331 + `fd.c` 313) e `arch/x86/kernel/process/gui.c` (1460 -> 971 righe + `gui_sys.c` 517); audit completo `KERNEL_TEST_*` (0 attivi in `ordinary`, 3 in Meson/Rust, 76 in profili PowerShell legacy registrati come `D-011`); `layout-check.ps1` PASS (1034 file) + 3/3 boot QEMU SMP PASS.

## Task corrente
- **Nessuno (Blocco A + B + C chiusi).** In attesa di push su `origin/main`, revisione di rotta 5/5 e scelta del prossimo obiettivo.

## Decisioni recenti
- Focus esclusivo su `Blocco A -> Blocco B -> Blocco C` prima di aprire nuovi fronti o hardware fisico.
- Subito dopo Blocco C: pulizia/test CI di `lib/security/` e consolidamento pre-hardware (blitter GOP SSE2, VT-d IOMMU in QEMU, `boot.cfg` SAFE mode, reboot/poweroff ACPI).

## Problemi aperti e limiti noti
- Vedi `docs/debt.md` per l'elenco strutturato di tutto il debito tecnico aperto e le condizioni di rientro.
- Non ancora provato su hardware fisico reale.
