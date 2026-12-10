# Debito tecnico (`docs/debt.md`)

Ogni scorciatoia o limite noto è registrato qui con motivo e condizione di rientro.

| ID | Data | Area / File | Debito e motivo | Condizione di rientro | Stato |
|----|------|-------------|-----------------|-----------------------|-------|
| D-001 | 2026-12-09 | `arch/x86/kernel/process/image.c` | KPTI parziale: `UserRoot` mappa ancora `SLOT_IMAGE`, `WINDOWS_SLOT` e `AP_SLOT` (solo `HEAP_SLOT` escluso). | Separare sezione trampoline KPTI dedicata da `SLOT_IMAGE` in un task ABI dedicato. | Aperto |
| D-002 | 2026-12-09 | `arch/x86/kernel/process/image.c` | Stack kernel syscall per-processo allocato su heap senza guard page (solo canary controllato al ritorno). | Migrare allocazione kstack a finestra virtuale con pagina di guardia non mappata. | Aperto |
| D-003 | 2026-12-09 | `arch/x86/kernel/process/syscall.c` | `sys_sys_info`, `sys_net_info`, `x86_gui_sys_gpu_info` accessibili senza capability dedicata per compatibilità con `sysmon`/shell. | Introdurre `KERNEL_BUDGET_FLAG_SYSINFO` quando si definiscono profili utente sandboxati stretti. | Aperto |
| D-004 | 2026-12-09 | `kernel/net/tcp.c`, `net.c` | Mancano SYN cookie crittografico, rate-limit Challenge ACK/ICMP e quota spazio disco `FS_WRITE`. | Aggiungere quando lo stack di rete sarà esposto a traffico reale su hardware fisico. | Aperto |
| D-005 | 2026-12-09 | `integrity/`, `manager/lifecycle/` | Store e canary in `.bss` scrivibile (sigillo logico, non ancora PTE read-only); `LIFECYCLE_FLAG_PARALLEL` ancora sequenziale su BSP. | Mappare pagine store RO dopo `seal()` e abilitare dispatch parallelo sugli AP. | Aperto |
| D-006 | 2026-12-09 | `bridge/service/rust/status/main.rs` | Protocollo status di 2 byte fissi e catene `#[path]` invece di crate Cargo. | Migrare `bridge/` a crate Cargo vero con framing/seq quando `bridge` gestirà servizi reali. | Aperto |
| D-007 | 2026-12-09 | `lib/security/` | 6 sottocartelle con 4 wrapper da ~90 B, import via `#[path]` in `csprng.rs`, test non collegati a `test/meson.build` (fuori CI), CRC32 duplicato/mancante in `fat.rs` GPT. | Unificare in crate `lib/security`, collegare test in `test/meson.build`, condividere CRC32 e SHA-256. | Aperto |
| D-008 | 2026-12-09 | 12 file produzione > 1000 righe | `fat.rs` (1331), `xhci.c` (1261), `apps.rs` (1184), `tcp.c` (1140), `protocol.rs` (1133), `net.c` (1089), `libvoid.rs` (1080), `main.rs` (1034), `table.c` (1028), `xhci/native.c` (1024), `kernel/gui/gui.c` (1022), `syscall.c` (1019). | Spezzare progressivamente quando il singolo modulo viene toccato (mai refactor di massa). | Aperto |
| D-009 | 2026-12-09 | `kernel/vfs/rust/fat.rs` | Parser GPT verifica firma `"EFI PART"` e bounds ma non ricalcola CRC32 dell'header/array. | Riusare CRC32 condiviso da `lib/` (vedi D-007). | Aperto |
| D-010 | 2026-12-09 | `prova-xhci-cap` (branch locale) | Branch locale di prova del plugin `osdev-kit` rimasto in locale. | Eliminare su conferma esplicita dell'utente. | Aperto |
