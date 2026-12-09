# Avvio di VoidOS da chiavetta USB (PC fisico)

## 1. Generare l'immagine USB avviabile
Da `d:\VoidOS-public`, dopo aver compilato il bootloader UEFI e il kernel `ordinary`:

```powershell
.\kernel\build\meson-qemu-runner\qemu_runner.exe usb-image
```

Genera `kernel\build\voidos-usb.img` (64 MiB, layout GPT + singola partizione EFI System Partition FAT32):
- `LBA 0`: Protective MBR (`0xEE`)
- `LBA 1..33` e `LBA 131039..131071`: Primary & Backup GPT Header + Partition Entry Array (con CRC32 IEEE verificati)
- `LBA 2048..131038`: Partizione ESP FAT32 (`VoidOS ESP`) con `/EFI/BOOT/BOOTX64.EFI`, `/EFI/BOOT/KERNEL.ELF`, `/EFI/BOOT/boot-check.txt`, `/HELLO.TXT`, `/ETC/UI/THEME.VSS` e tutti i binari utente `/BIN/*.ELF`.

Opzioni disponibili:
- `--image <path>`: kernel ELF personalizzato (default `kernel/build/meson-kernel/kernel.elf`)
- `--loader <path>`: bootloader UEFI personalizzato (default `arch/x86/boot/uefi/build/esp/EFI/BOOT/BOOTX64.EFI`)
- `--out <path>`: percorso immagine di output (default `kernel/build/voidos-usb.img`)

## 2. Scrivere l'immagine su chiavetta fisica (in sicurezza)
**Non usare mai `dd` o script automatici senza verificare il disco bersaglio.**
1. Inserisci una chiavetta USB vuota (tutti i dati sulla chiavetta verranno cancellati).
2. Apri **Rufus** (o **BalenaEtcher**).
3. Seleziona la chiavetta USB corretta e scegli `kernel\build\voidos-usb.img`.
4. Avvia la scrittura in modalità **DD / Raw Image** (se Rufus lo chiede).

## 3. Requisiti del PC fisico
- Firmware **UEFI x86-64** (non Legacy/CSM) con **Secure Boot disabilitato** (`BOOTX64.EFI` non è ancora firmato).
- CPU x86-64 con `RDRAND` o `RDSEED` (il kernel è fail-closed se manca entropia hardware).
- Controller USB **xHCI** (porte USB 3.0 o 2.0 collegate al controller xHCI) per il mount di `/` dalla chiavetta e input tastiera/mouse USB.
