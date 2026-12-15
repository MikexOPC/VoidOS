# Stato di VoidOS

## Aggiornamento del 15 dicembre 2026 - task 4.7

Il Manager esegue il piano DAG per ondate parallele (`lifecycle_run_startup_parallel`,
flag `LIFECYCLE_FLAG_PARALLEL` e `LIFECYCLE_FLAG_BSP_ONLY`, fallback sequenziale su
1 CPU). Sul backend x86 `startup_arch_parallel_batch` distribuisce i driver PCI
indipendenti (`virtio_blk`, `ahci`, `nvme`, `xhci`, `net`) su BSP + AP (fino a 4
worker incluso il BSP). Il BSP pubblica gli slot e invia gli IPI in
`startup_arch_parallel_batch`. Gli AP eseguono `x86_startup_ap_poll`.
Sono stati protetti con lock a rank crescente:
`iommu_lock` (180), `irq_bsp_lock` / `x86_irq_registry_bsp_*` (240), `window_lock`
su `X86_KERNEL_PAGE_WINDOW` / `x86_apic_borrow` (250) e la serializzazione per
riga in `kernel_log()`. È stato inoltre corretto il trampoline AP (`entry.asm`)
che lasciava `CR0.CD` (bit 30) e `CR0.NW` (bit 29) a `1` dal reset SIPI (cache
disabilitata su tutti gli AP).

Task 4.7 **PARZIALE**. Il backend ritira i lavori pendenti e attende quelli
presi in carico prima di restituire il workspace. La barriera usa il PM
timer anche senza TSC. Il Manager conserva gli esiti individuali per il
rollback e il BSP inizializza il lock IRQ prima dei driver.

Su SMP con runtime AP pubblicato, l'ultimo AP sorveglia il BSP durante
l'avvio e il rollback. Dopo 30 s senza avanzamento rilevato arresta il
boot con `LIFECYCLE_BSP_STALLED`. Il PM timer fornisce il tempo di avvio
anche senza TSC. Con due CPU i driver partono in sequenza sul BSP.
Con una CPU manca la supervisione indipendente e le durate senza TSC
possono restare a zero.

Su ordinary `EFFE45B4...` con QEMU/OVMF TCG, 10/10 boot SMP 4 e zero
overrun. Altri 5/5 boot con SMP 1, 2, 8, solo USB e senza GUI.
Stress SMP 4 di 3+3 minuti con 65 migrazioni e 11484 pagine libere
in tutti i 121 campioni. Host 87/87 con esecuzione diretta dei comandi Meson.
Lo stress di 30+30 minuti riguarda il precedente ELF `35631B5D...`.
Vedi [validazione](validation/consolidamento.md).
Rimangono: hardware fisico non verificato, supporto RMRR assente, attese di I/O
contabilizzate nel budget di esecuzione, limite noto D-008 sui file grandi
(`manager/lifecycle/lifecycle.c` a 1423 righe, divisione rinviata alla task 6).
Errori di invio, ritardi AP e stallo BSP provati nel backend x86 su host
con IPI e tempo simulati.

## Immagine di produzione (3 dicembre 2026)

`ordinary`, compilata con Meson e Ninja, avvia il loader UEFI, il kernel,
init e la shell. Le verifiche attuali sono su QEMU/OVMF q35 TCG.

- BSP e AP hanno dispatcher permanenti, IRQ comuni, preemption e supporto
  **x2APIC** (abilitazione automatica via `CPUID.01H:ECX[21]` e `IA32_APIC_BASE`
  bit 10 `EXTD` su BSP e AP con accessi MSR `0x800..0x83F`, ICR 64-bit `0x830`,
  EOI `0x80B` e fallback automatico su xAPIC MMIO quando non disponibile). La
  sessione PS/2 possiede e rilascia task, stack, IRQ e binding. Il BSP resta
  attivo dopo `exit` e senza PS/2. Task e affinità usano tabelle dinamiche, con
  capacità x86 fino a 64 task e 222 vettori sottoscrivibili per CPU.
- Processi Ring 3 isolati, canali IPC (copia diretta senza staging ridondante,
  `os_mem_copy` 64-bit in `lib/memory/copy.h`, e ring buffer SPSC SHM
  anti-TOCTOU ABI-compatibile C/Rust in `lib/containers/shm_ring.h` e `libvoid`)
  e syscall protette con stack
  syscall per processo (16 KiB, mappato solo in `KernelRoot`), `CopyScratch` e
  chunk I/O VFS/TCP da **4 KiB**, capability granulari derivate dal padre
  (`SPAWN`, `DISPLAY`, `FS_WRITE`, `NET`, `CONSOLE`), quota TCP per-PID (64
  socket/PID) e sospensione sicura delle syscall lunghe via timer quando `IF=1`,
  `lock_depth == 0` e fuori da copia/sezioni transazionali. Il VFS carica ELF
  dal disco FAT32. `proc` verifica IPC BSP/AP, VFS, fault isolato e cleanup.
  L'immagine utente arriva a 14 MiB (3584 pagine su 8 PT), con stack da 64 KiB
  e guard page.
- VirtIO-blk (MSI-X, vettore `0x44`), AHCI SATA (MSI, vettore `0x45`) e
  **NVMe PCIe 2.0c** (`01:08:02`, MSI-X vettore `0x48`, fallback
  `KERNEL_NVME_ABSENT` se assente, mount automatico su `/` in assenza di
  VirtIO-blk oppure su `/nvme`) completano l'I/O via interrupt con attesa
  `sti; hlt` sul BSP (`pause` su AP o se `IF=0`) e cleanup pulito allo
  shutdown. FAT32 supporta lettura, scrittura, `unlink`, `mkdir`, `rmdir`,
  `rename`/`mv` (anche LFN, tra directory e su directory con aggiornamento
  `..`), sottodirectory annidate, nomi lunghi (LFN fino a 63 caratteri con
  alias 8.3 anti-collisione e pulizia completa delle entry LFN su rimozione)
  e timestamp reali da RTC CMOS (`CRT`/`WRT`/`LST`).
- Controller USB **xHCI 1.2** (PCI `0C:03:30`, MSI-X/MSI vettore `0x46`,
  fallback silenzioso `KERNEL_XHCI_ABSENT` se assente) con enumerazione e
  **hotplug runtime** sul root hub (`Disable Slot` + riutilizzo pagine DMA),
  **Hub USB 2.0 esterni** (`Class 0x09`, `Route String` + `TT`),
  **HID Boot e Report Protocol 1.11** (tastiera USB in shell testuale e GUI,
  mouse USB e puntatore assoluto `usb-tablet` con parser HID Report Descriptor
  e `kernel_gui_input_push_mouse_abs` in GUI) e
  **USB Mass Storage** (Bulk-Only Transport + SCSI `READ(10)`/`WRITE(10)`/`READ CAPACITY(10)`,
  block device con cache a 64 settori con **unmount/remount VFS live** su `/usb`).
- Rete **VirtIO-net** (VirtIO 1.2 §5.1, PCI `0x1AF4:0x1041`/`0x1000`, MSI-X
  vettore `0x47`, fallback `KERNEL_VIRTIO_NET_ABSENT` se assente) e **Intel
  `e1000`/`e1000e`** (`8254x`/`82574L`/`I217`/`I219`, PCI `0x8086`, MSI vettore
  `0x49` o polling, fallback automatico quando `VirtIO-net` è assente) dietro
  interfaccia astratta `KERNEL_NET_DEVICE`, stack di protocolli `no_std`
  panic-free in Rust (`Ethernet II`, `ARP`, `IPv4`, `ICMP`, `UDP`, `DHCPv4`,
  `DNS` RFC 1035, `TCP` client/server RFC 9293 con `listen`/`accept` e `TIME_WAIT`),
  syscall `30..36, 40..41` (`SYS_NET_*`),
  wrapper `libvoid` e comandi reali `net`, `ping <ip|host>`, `http <host> [path]`
  nel Terminale Ring 3 (`avvia.bat` avvia QEMU con `-netdev user -device virtio-net-pci`).
- Modulo separato **`integrity/`** (`integrity/integrity.{h,c}` + policy di
  sicurezza Rust `no_std` in `integrity/security/rust/policy.rs`, zero
  allocazioni heap, dual-canary CSPRNG testa/coda fail-closed sullo store,
  sigillo post-boot `integrity_seal()`, anti-boot-loop a massimo 1 retry
  essenziale, cooldown 5 s / tetto 3 recovery in background): controllo
  essenziale sincrono al boot (`KERNEL_INTEGRITY_BOOT_OK`) + monitor
  silenzioso periodico in background (incluso **`bridge`** con recovery
  reap+respawn) + syscall `42..43` (`SYS_INTEGRITY_*`, protette da
  `KERNEL_BUDGET_FLAG_INTEGRITY`) + notifica discreta nel desktop
  `user-ui.elf` con pulsanti **Riavvia** / **Ignora**.
- Modulo **`bridge/`** isolato in sandbox stretta: `/bin/bridge.elf` viene
  avviato con budget dedicato (`MaxImagePages = 32`, `MaxOpenFiles = 1`,
  `CpuBudgetMs = 200`, `Flags = 0` — zero privilegi), loop di dispatch
  limitato a 16 step per evitare freeze del dispatcher, `/bin/ui.elf` privato
  di `KERNEL_BUDGET_FLAG_CONSOLE`, e controllo di salute + recovery automatico
  collegati a `integrity/`.
- Modulo separato **`manager/lifecycle/`** (`manager/lifecycle/lifecycle.{h,c}`
  + planner `no_std` panic-free Rust in `manager/lifecycle/security/rust/planner.rs`,
  zero allocazioni heap, dual-canary CSPRNG + `lifecycle_seal()`): costruisce
  e valida il piano a **pesi e sottopesi** (`1.0 iommu` → `2.0..2.3`
  storage/USB → `3.0 vfs` / `3.1 net` → `4.0 security+integrity`), passa
  l'handoff firmato dal bootloader UEFI (`LIFECYCLE_HANDOFF_READY` in
  `BOOT_START_INFO`, 560 byte), orchestra accensione ordinata
  (`KERNEL_LIFECYCLE_BOOT_OK`) e spegnimento inverso pulito
  (`KERNEL_LIFECYCLE_SHUTDOWN_OK`).
- NX, WP, SMEP, SMAP, UMIP, guard page, canary, entropia hardware e CSPRNG
  hanno verifiche nell'immagine ordinaria. KPTI esclude heap kernel, vista
  ricorsiva, backbuffer GUI e slot device dalla vista utente, e abilita
  **PCID (`CR4.PCIDE` + `CR3.NOFLUSH`, PCID 1 kernel / PCID 2 utente)** su BSP
  e AP (con flush di PCID 2 al cambio processo e su ripresa di syscall sospese,
  fallback automatico `KERNEL_PCID_ABSENT` se non esposto dalla CPU).
- Seriale COM1 con FIFO 16550A da 16 byte e spinlock atomico SMP (bypassato
  in panic); `KERNEL_PREEMPT_DEFERRED_LINE = 0` nei boot misurati. Avvio
  supportato anche senza seriale COM1 (`KERNEL_UART_ABSENT`), con rendering
  diretto su framebuffer GOP dei log precoci e delle schermate di panic.
- Preparazione PC fisico: boot supportato senza COM1, senza controller PS/2
  (`KERNEL_PS2_INPUT_ABSENT` con apertura console/GUI e input USB xHCI), da
  chiavetta USB come root `/` in assenza di VirtIO-blk (`KERNEL_VFS_USB_ROOT_MOUNTED`),
  supporto partizioni **GPT** (`0xEE` + `"EFI PART"` + ESP/Basic Data GUID) nel
  VFS FAT32, generatore Rust `qemu_runner usb-image` (`voidos-usb.img` 64 MiB
  GPT + ESP FAT32, guida in `docs/usb-boot.md`) e skip non bloccante dei dischi
  SATA AHCI non-FAT (`KERNEL_VFS_BOOT_SKIPPED`).
- La shell offre `help`, `print`, `status`, `bridge status`, `proc`, `fl`,
  `rp`, `write`, `rm`, `sync`, `ap`, `gui`, `exit`.
- Il desktop (`gui`) avvia il compositor Slint e il Terminale come processo
  separato: aggiornamento incrementale a celle del Terminale, buffer persistente
  nel compositor, merge rettangoli basato sul costo, mapping kernel RO
  persistente del backbuffer senza `invlpg` né buffer intermedio (`IF=1`),
  attese su eventi (`SYS_GUI_WAIT` / `ipc_wait_readable`), drenaggio equo
  round-robin, coalescing mouse con resync su overflow e RTC letto una volta
  sola all'init. Il cursore serializza ripristino e composizione dell'area
  18×18 con il present; la copia dei rettangoli conserva `IF=1`.

## Lavoro corrente

**Milestone 7 — USB xHCI + HID + Mass Storage + Hub — fatta (su QEMU TCG).**
Implementato driver xHCI 1.2 (BIOS handoff, `HCRST`, DCBAA/Scratchpad, Command/Event/Transfer Ring, enumerazione e hotplug runtime sul root hub con `Disable Slot` e riutilizzo pagine DMA senza leak, Hub USB 2.0 esterni `Class 0x09` con `Evaluate Context`/`Route String`/`TT`, Control Transfer, Interrupt IN e Bulk IN/OUT) con backend x86 PCI ECAM/DMA/MSI-X (`0x46`), binding IRQ dedicato su evento `3`, tastiera USB in shell e GUI, mouse USB in GUI, e USB Mass Storage (BOT + SCSI) con `kernel_vfs_unmount` e hotplug VFS live su `/usb`. Corretto anche il controllo idle HPET/LAPIC (`x86_lapic_idle_except`) per consentire i vettori MSI/MSI-X `0x44..0x4F` pendenti in IRR all'uscita da `hlt`.
**Milestone 7 — x2APIC — fatta (su QEMU TCG e WHPX).** Abilitato x2APIC su BSP
e tutti gli AP con fallback automatico su xAPIC; verificati timer LAPIC, IPI
INIT/SIPI, IPI di servizio/TLB shootdown, console wake AP1→BSP, NMI panic SMP e
multi-app GUI.
**Desktop, VirtIO-GPU 2D reale, cursore hardware e Window Manager — fatta (su QEMU TCG).**
Attivato il driver **VirtIO-GPU 2D** nell'immagine di produzione `ordinary` (anche senza VT-d IOMMU tramite DMA diretto e senza GOP tramite mode-setting nativo, più gestione `VIRTIO_GPU_EVENT_DISPLAY` / `kernel_gui_display_rebind`) e il **cursore hardware su `cursorq`** (64×64 `B8G8R8A8_UNORM`, `X86_GPU_CAP_HW_CURSOR`, con fallback software su GOP). Nel desktop Ring 3: Terminale stile console con font 9×18 anti-alias, scrollback multi-pagina a 256 righe con scrollbar e comandi reali (`help`, `print`, `fl`, `rp`, `write`, `rm`, `mkdir`, `rmdir`, `mv`, `sync`, `clip`, `paste`, `net`, `ping`, `http`, `clear`, `exit`), clipboard IPC fino a 4 KiB via SHM (`MSG_CLIPBOARD_*`, `Ctrl+C`/`Ctrl+V`, fallback inline ≤ 48 byte, copia percorso dal File Manager con `c`), scroll rotellina mouse end-to-end da PS/2 IntelliMouse (4 byte) e USB HID (`KERNEL_INPUT_SCROLL` → `MSG_INPUT_SCROLL` in File Manager e Terminale), blur nativo del dock generato dallo sfondo con orologio italiano (CET/CEST), punto per app ridotte e barra di ricerca interattiva nel dock (`Search...` con popup e avvio con Invio), drag fluido su coordinate assolute, wallpaper cachato 1:1, massimizzazione/ripristino e resize interattivo animati (`MSG_RESIZE_WINDOW` con ridisegno nativo in `terminal`, `sysmon` e `files`, angoli inferiori arrotondati sul Default Dock), heap SHM multi-regione in `libvoid`, layout responsive per qualsiasi risoluzione e launcher desktop con `-display gtk,zoom-to-fit=on`.
**Milestone 7 — Rete (`VirtIO-net` + DHCPv4/DNS/TCP + Ring 3) — fatta (su QEMU TCG SLIRP).**
Implementato driver `VirtIO-net` (`KERNEL_NET_DEVICE`, MSI-X `0x47`), stack Rust `no_std` panic-free (Ethernet/ARP/IPv4/ICMP/UDP/DHCPv4/DNS/TCP client), orchestrazione `kernel/net/net.c` (cache ARP 64 voci, 32 connessioni TCP con RX ring buffer da 8 KiB), syscall `30..36` validate con `x86_process_copy_range`/`x86_process_copy_user`, wrapper `libvoid` e comandi `net`, `ping` e `http` nel Terminale GUI Ring 3 (verificati live con DHCP `10.0.2.15`, ping `10.0.2.2` e `http example.com` -> `HTTP/1.1 200 OK`).
Restano: prova interattiva WHPX e hardware fisico (xHCI USB, x2APIC, NIC fisica).
Il cancello "base solida" (10/10 boot + soak da 30+30 minuti senza errori né
perdite di memoria) è **chiuso** su QEMU TCG. L'ingresso interattivo è `gui`.

## Limiti noti

- Hardware fisico non è ancora stato provato (inclusi driver NIC fisici reali).
  Il boot è fail-closed sull'entropia hardware: richiede CPU x86-64 con `RDRAND`
  o `RDSEED` (`KERNEL_ENTROPY_ABSENT` arresta l'avvio per scelta di sicurezza).
- Lo stack di rete supporta solo IPv4, TCP client/server RFC 9293 (con `listen`/`accept`
  + backlog, `SYN_RCVD`, `TIME_WAIT` 2 s con ACK su FIN duplicati e reap, riordino RX
  out-of-order on-demand + FIN OOO, stima RTT/RTO RFC 6298 con backoff esponenziale,
  Fast Retransmit RFC 5681 su 3 dup-ACK, zero-window probe e Window Update ACK;
  niente TLS/HTTPS), `VirtIO-net` e **Intel `e1000e` (`82574L`,
  MSI `0x49`)** verificati live su QEMU SLIRP (`DHCP` + `ping`); `e1000` PCI
  legacy (`82540EM`, senza MSI) inizializza ma va in timeout DHCP su QEMU TCG.
- USB xHCI supporta hub USB 2.0 esterni in cascata fino a 5 livelli (tier 1..5,
  Route String 20 bit + propagazione TT; hotplug dinamico sulle porte downstream
  degli hub non ancora abilitato) e fino a 4 dispositivi USB Mass Storage
  simultanei (`/usb`, `/usb1`, `/usb2`, `/usb3`, settori 512 byte, LUN 0) con
  hotplug VFS live.
- Lo scheduler usa ancora un ticket lock condiviso (rank 900). La contesa
  misurata su 4 CPU è 0,45% in boot ordinario e 0,63% (`172.650 / 27.271.834`)
  su 60 minuti di soak (30 min attivi + 30 min idle, picco 25.856 poll); la
  migrazione a runqueue per-CPU resta lavoro futuro.
- Le syscall transazionali su lease fisiche (`SYS_SPAWN`, `SYS_DISPLAY_ACQUIRE`,
  `SYS_SHM_*`, `SYS_PROCESS_STOP`) disabilitano la sospensione syscall per
  mantenere coerente il budget fisico.
- GUI e creazione dei suoi processi operano sul BSP; input PS/2 e USB HID,
  rendering software (heap compositor Slint adattivo fino a 16 MiB, SHM fino a
  32 MiB). Gli AP mantengono i percorsi IPC supportati.
- Clock e uptime: quando la CPU espone **Invariant TSC** (`CPUID.80000007H:EDX[8]`),
  il kernel lo calibra al boot (`CPUID.15H` o contro PM timer ACPI) e lo usa per
  uptime monotonico a 64 bit e `KERNEL_CLOCK` a 1 MHz nei driver PCI/rete/GUI
  (senza VM-exit `inpd`); su QEMU TCG/WHPX Windows `invtsc` non è esposto quindi
  il boot QEMU ricade automaticamente sul PM timer ACPI a 24 bit (il percorso
  attivo Invariant TSC è verificato sulla CPU host in `tsc_host`, non ancora al
  boot su hardware fisico). I lock per-CPU e il budget di turno usano il PM timer.
- Heap kernel scalato dinamicamente al boot in base alla RAM fisica libera
  (32–96 MiB in passi da 2 MiB) ed **espandibile automaticamente a runtime**
  su OOM (`kernel_heap_set_grow` + `x86_heap_grow_private`, segmenti multipli
  da 2 MiB + traduzione DMA multi-segmento `x86_heap_virt_to_phys`, fino a
  6 MiB di slab), protetto con **canary 64-bit casuale per-boot da CSPRNG
  miscelato per indirizzo**, **randomizzazione della scelta slot negli slab**
  (`kernel_heap_set_entropy`), zero-fill e poison-on-free `0xCC`; anche l'heap
  userspace (`userspace/lib/heap.rs`) applica **tail canary per-blocco con
  quarantena su corruzione** e **poison-on-free `0xCC`**. Allocatore fisico a
  4096 lease / 4096 extent (validazione hot-path O(Count)) e limiti SHM fino
  a 512 oggetti / 2048 mapping / 64 MiB per oggetto. Il primo `init` resta
  incorporato; i programmi successivi vengono caricati dal VFS.
- La vista utente conserva le mapping supervisor minime per le transizioni.
  Le mitigazioni speculative (`IA32_SPEC_CTRL` IBRS/STIBP) vengono abilitate su BSP e su tutti gli AP quando supportate dalla CPU. **ASLR userspace** è attivo con `kernel_random_u64()` su tutti i processi Ring 3: base ELF PIE (`ET_DYN` + `R_X86_64_RELATIVE`, ~12 bit), stack utente su PT dedicata in `[0x02000000, 0x10000000)` con guard page e jitter 16B (~23 bit) e mapping SHM su 384 slot PD (768 MiB); manca ancora KASLR del kernel.
- L'isolamento DMA tramite **Intel VT-d IOMMU multi-device** (`DRHD`, 3/4-level
  second-level page tables per-BDF, deny-by-default su tutta la RAM non mappata,
  `RMRR` rifiutato fail-safe) è compilato nell'immagine di produzione `ordinary`
  e collegato a `VirtIO-blk`, `AHCI`, `NVMe`, `xHCI`, `VirtIO-net` ed `e1000`/`e1000e`
  (con fallback automatico `KERNEL_IOMMU_ABSENT` quando `DMAR` è assente).
  Verificato live su QEMU q35 con `-device intel-iommu,intremap=off` (`TE=1`,
  `VirtIO-blk`, `e1000e`, `VirtIO-net`, `xHCI`, mount VFS, DHCP + ping senza fault);
  non ancora provato su hardware fisico reale.
- Dubbio storico del 15 novembre 2026 (`K4TLBACK` in 1 sessione su 21 con tre
  QEMU paralleli): corretto l'ordine di controllo `XIS_ACK` prima del timeout +
  IPI fan-out parallelo; verificato 10/10 boot consecutivi `--ordinary-shell --smp 4`
  senza errori (non ancora ripetuto lo stress con tre QEMU paralleli).
  Causa ignota; nove ripetizioni diagnostiche non lo hanno riprodotto.

## Prove storiche del 3 dicembre

Verifiche correnti sull'immagine di produzione (x2APIC + NVMe PCIe + AHCI SATA + xHCI HID/MSC/Hub + VirtIO-GPU 2D/cursorq + Window Manager animato + Rete VirtIO-net/DHCP/DNS/TCP):
36/36 test host (`meson test`, ASan inclusi `nvme_host`, `virtio_net_host`, `net_protocol_rust`, `libvoid_rust`, `libui_rust`, `gui_host`, `xhci_host`, `heap_host`, `physical_allocator_host` e `vfs_fat_host`), 2/2 test `qemu-runner`, 3/3 boot `--ordinary-shell --smp 4` (fallback `KERNEL_NVME_ABSENT`), 3/3 boot live QEMU `-device nvme` senza `virtio-blk` (`KERNEL_NVME_READY`, `KERNEL_VFS_NVME_ROOT_MOUNTED`, `KERNEL_VFS_EXEC_OK`, `KERNEL_USER_SHELL_OK`, `KERNEL_CONSOLE_SHELL_OPEN`) + 1/1 boot dual VirtIO-blk + `/nvme`, 1/1 boot multi-app `--ordinary-gui 1 --smp 4` (`qemu-runner-18ebf0ba7ff77a18-20b0`), prova live `-netdev user -device virtio-net-pci` con Terminale Ring 3 (`net`, `ping 10.0.2.2`, `http example.com` -> `HTTP/1.1 200 OK`), 10/10 boot `--ordinary-shell --smp 4` (`qemu-runner-18ebed8b9fd98e70-8198`), prove live VirtIO-GPU/USB/xAPIC/WHPX e 1/1 soak continuo `--ordinary-soak 30 --smp 4` (`qemu-runner-18eba603e3ccafc4-2fc8`, 30+30 min, 248 round, 0 overruns, 0 perdite).
Validazioni in [gui.md](validation/gui.md),
[consolidamento.md](validation/consolidamento.md),
[processi.md](validation/processi.md), [storage.md](validation/storage.md),
[exec.md](validation/exec.md) e [sicurezza.md](validation/sicurezza.md).
