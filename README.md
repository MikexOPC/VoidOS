# VoidOS

VoidOS è un sistema operativo sperimentale x86-64 con un bootloader UEFI
proprio e un kernel scritto in C, Assembly e Rust. Il progetto punta a
eseguire programmi isolati, caricati da disco, su tutte le CPU.

Il profilo Meson `ordinary` avvia il kernel, inizializza la memoria e i core
secondari e, con SMEP e SMAP disponibili, esegue un programma Rust
incorporato in ring 3. Con un controller PS/2, `ordinary` apre la shell
con tastiera e mouse e può interrogare il servizio `bridge` in ring 3.
Il dispatcher BSP continua dopo `exit` e senza controller PS/2, con
timer attivo e interrupt abilitati durante l'attesa. Lo
[stato del progetto](docs/status.md) riporta le capacità e i limiti di ogni
profilo.

## Stato attuale e limiti noti

Il profilo `ordinary` include:
- Scheduler preemptive SMP su BSP e AP con x2APIC/xAPIC, processi Ring 3 isolati con KPTI, IPC cross-CPU, entropia hardware (RDSEED/RDRAND), HMAC-DRBG e stack canary.
- Storage VirtIO-blk, AHCI SATA, NVMe PCIe e USB Mass Storage (xHCI 1.2 + hub USB 2.0 + HID), VFS FAT32 completo (`mkdir`/`rmdir`/`rename`/LFN/timestamp RTC) e caricamento ELF da disco (`sh`, compositor `ui`, Terminale, File Manager, Sysmon; solo il primo `init` di bootstrap resta incorporato).
- Rete `VirtIO-net` con stack Rust `no_std` (Ethernet/ARP/IPv4/ICMP/UDP/DHCPv4/DNS/TCP client) e desktop GUI con VirtIO-GPU 2D e cursore hardware.

Limiti ancora aperti: nessuna prova su hardware fisico (tutte le verifiche sono su QEMU/OVMF), rete solo IPv4/TCP client senza TLS né driver NIC fisici, GUI/SHM vincolate al BSP, nessuna ASLR/KASLR, e il dubbio aperto `K4TLBACK` sullo shootdown TLB. Vedi lo [stato del progetto](docs/status.md).

## Prerequisiti su Windows x64

- PowerShell 7, Python, Meson 1.12.1 o successivo e Ninja. Meson, Ninja e
  `rustc` devono essere nel PATH.
- Visual Studio 2022 Build Tools con gli strumenti C/C++ e MASM x64 nella
  posizione attesa `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC`.
  Il kernel e il loader scelgono la versione più recente in quella cartella
  (14.44.35207 nella prova). Servono gli header UCRT del Windows SDK sotto
  `C:\Program Files (x86)\Windows Kits\10\Include` (10.0.26100.0 nella prova).
- Rust per `x86_64-pc-windows-msvc` con il target aggiuntivo
  `x86_64-unknown-none` (rustc 1.98.1 nella prova).
- QEMU x86-64 con OVMF (QEMU 11.1.0 nella prova). Il runner cerca
  `qemu-system-x86_64.exe` in `C:\Program Files\qemu` e i file
  `edk2-x86_64-code.fd` e `edk2-i386-vars.fd` nella sottocartella `share`.
  Per un'installazione altrove, il runner accetta `--qemu-dir`.
- NASM 3.01 va nella cache `kernel/build/tools/nasm-3.01` del checkout.
  Il comando seguente scarica il pacchetto fissato da nasm.us e ne verifica
  gli hash.

## Compilazione e avvio

Per avviare il desktop su Windows, esegui `avvia.bat` dalla radice del
repository dopo la preparazione dei prerequisiti e del loader UEFI.
Il launcher compila kernel e programmi, usa WHPX con SDL e apre `gui`
automaticamente. `avvia.bat --tcg` seleziona TCG. `QEMU_DIR` permette di
specificare una diversa installazione QEMU.
Il disco FAT32 di sviluppo viene rigenerato a ogni avvio dai programmi
appena compilati. Dischi e log sono conservati in `kernel/build/desktop-*`.

Da PowerShell 7, nella radice del repository, esegui in ordine questi comandi.
Su una build già configurata puoi saltare i due passaggi `meson setup`. Scarica
NASM alla prima preparazione della cache.

```powershell
./arch/x86/kernel/cpu/percpu/startup/scripts/assembler.ps1 -Download
meson setup kernel/build/meson-kernel kernel --vsenv -Dprofile=ordinary
meson compile -C kernel/build/meson-kernel
meson test -C kernel/build/meson-kernel
./arch/x86/boot/uefi/scripts/build.ps1 -BootKernel
meson setup kernel/build/meson-qemu-runner test/tooling/qemu-runner --vsenv
meson compile -C kernel/build/meson-qemu-runner
./kernel/build/meson-qemu-runner/qemu_runner.exe --ordinary --image kernel/build/meson-kernel/kernel.elf --boots 1 --smp 4
```

Per compilare ed eseguire le suite host unificate (C con ASan e Rust) tramite Meson:

```powershell
meson setup kernel/build/meson-host-tests test --vsenv
meson compile -C kernel/build/meson-host-tests
meson test -C kernel/build/meson-host-tests
```

Meson produce `kernel/build/meson-kernel/kernel.elf` e controlla la parità
con il piano di build. Lo script UEFI compila il loader `BOOTX64.EFI` e ne
esegue i test host. Il runner prepara una ESP con il loader e l'ELF Meson,
avvia una VM senza finestra grafica, controlla i marker seriali e scrive
`results.json` e i log nella directory indicata da `Evidence`.

I sorgenti del kernel sono in [kernel/](kernel/) e [arch/x86/](arch/x86/).
Consulta la [mappa del codice](docs/architecture.md), la [roadmap](docs/roadmap.md) e la [guida agli script](scripts/README.md).
Il codice del progetto è distribuito con licenza [GPL-3.0-only](LICENSE).
Il font Cascadia Mono e i dati derivati del font mantengono la
[SIL Open Font License 1.1](arch/x86/kernel/drivers/video/framebuffer/font/LICENSE).
La [provenienza e l'hash del font sorgente](arch/x86/kernel/drivers/video/framebuffer/font/source/origin.json)
sono registrati insieme al file originale.

## Partecipare

Consulta le [linee guida per contribuire](CONTRIBUTING.md), il
[codice di condotta](CODE_OF_CONDUCT.md) e la
[policy per le segnalazioni di sicurezza](SECURITY.md).
