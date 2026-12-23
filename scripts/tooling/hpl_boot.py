"""Build disposable FAT disks for HPL using an ordinary-shell boot as template."""

import argparse
import hashlib
import re
import shutil
import struct
import subprocess
import time
from pathlib import Path

BINARIES = {
    "INIT": "init", "BRIDGE": "bridge", "WORKER": "worker", "SH": "sh",
    "UI": "ui", "TERMINAL": "terminal", "SYSMON": "sysmon", "FILES": "files",
    "CPPPROBE": "cpp-probe", "HPL": "hpl", "HPLUI": "hplui",
}
MARKERS = (
    "CPP17_RING3_OK", "HPL_STD_OK", "HPL_RING3_OK sum=42", "HPL_TTF_PIXELS_OK", "HPL_UI_PRESENT_OK",
    "HPL_ERRORS_OK", "HPL_RESIZE_OK 400x260", "HPL_PEER_LOSS_OK",
    "VoidOS init vfs supervisor ok", "KERNEL_USER_SHELL_OK",
)
SECTOR = 512
DATA = 516 * SECTOR
SAMPLE = "HPL caff\u00e8\t\U0001f30d\r\n" * 256 + "last"


# ====== wc_result ======

def wc_result(text, path):
    return (
        f"lines={len(text.splitlines())} words={len(text.split())} "
        f"chars={len(text)} bytes={len(text.encode('utf-8'))} {path}"
    )


WC_MARKERS = (
    "hplwc: cannot open file",
    "HPL: embedded NUL in text file",
    wc_result("HPL caff\u00e8", "/hpltest.tmp"),
    wc_result(SAMPLE, "/bin/sample.txt"),
)


# ====== pack_disk ======

def pack_disk(template, production, hpl, wc):
    disk = bytearray(16 * 1024 * 1024)
    with (template / "vblk.img").open("rb") as stream:
        prefix = stream.read(DATA + 6 * SECTOR)
    if (len(prefix) != DATA + 6 * SECTOR
            or prefix[3:11] != b"VOIDOS  "
            or struct.unpack_from("<HBHB", prefix, 11) != (512, 1, 4, 2)
            or struct.unpack_from("<II", prefix, 32) != (32768, 256)
            or prefix[DATA + 32:DATA + 43] != b"BIN        "
            or prefix[DATA + SECTOR:DATA + SECTOR + 21] != b"VoidOS FAT32 disk ok\n"):
        raise ValueError("unexpected ordinary-shell disk layout")

    disk[:len(prefix)] = prefix
    disk[DATA + 96:DATA + SECTOR] = bytes(SECTOR - 96)
    directory = DATA + 2 * SECTOR
    disk[directory + 64:directory + SECTOR] = bytes(SECTOR - 64)
    tables = [4 * SECTOR, 260 * SECTOR]
    for table in tables:
        disk[table + 32:table + 256 * SECTOR] = bytes(256 * SECTOR - 32)

    cluster = 8
    font = (Path(__file__).resolve().parents[2] /
            "arch/x86/kernel/drivers/video/framebuffer/font/source/CascadiaMono-Regular.ttf")
    files = {
        f"{name:<8}ELF": (hpl if stem in ("hpl", "hplui") else production) / f"user-{stem}.elf"
        for name, stem in BINARIES.items()
    }
    files["DEFAULT TTF"] = font
    if wc:
        files["HPLWC   ELF"] = hpl / "user-hplwc.elf"
        files["SAMPLE  TXT"] = SAMPLE.encode("utf-8")
    if len(files) + 2 > SECTOR // 32:
        raise ValueError("bin directory exceeds its reserved cluster")
    for slot, (name, path) in enumerate(files.items(), 2):
        binary = path if isinstance(path, bytes) else path.read_bytes()
        offset = DATA + (cluster - 2) * SECTOR
        if (not binary or offset + len(binary) > len(disk)
                or (name.endswith("ELF") and not binary.startswith(b"\x7fELF\x02\x01"))):
            raise ValueError(f"invalid or oversized file: {path}")
        entry = directory + slot * 32
        struct.pack_into("<11sB", disk, entry, name.encode(), 0x20)
        struct.pack_into("<HI", disk, entry + 26, cluster, len(binary))
        disk[offset:offset + len(binary)] = binary
        end = cluster + (len(binary) + SECTOR - 1) // SECTOR
        for index in range(cluster, end):
            link = index + 1 if index + 1 < end else 0x0FFFFFFF
            for table in tables:
                struct.pack_into("<I", disk, table + index * 4, link)
        cluster = end
    return disk


# ====== check_resources ======

def check_resources(log, measure_heap, wc):
    samples = re.findall(
        r"HPL_RES cycle=(\d+) phys=(\d+) heap=(\d+) processes=(\d+) channels=(\d+)", log
    )
    if [int(row[0]) for row in samples] != list(range(7)):
        raise RuntimeError(f"incomplete resource samples: {samples}")
    if any(row[3:] != samples[0][3:] for row in samples):
        raise RuntimeError(f"unreaped processes or IPC channels: {samples}")
    print("Physical and kernel heap free pages:", [(r[1], r[2]) for r in samples])
    if not measure_heap:
        return
    if any(row[1:3] != samples[0][1:3] for row in samples):
        raise RuntimeError(f"free pages changed between UI cycles: {samples}")
    heaps = re.findall(
        r"HPL_HEAP alloc=(\d+) free=(\d+) live=(\d+) peak=(\d+) mapped=(\d+) errors=(\d+)", log
    )
    expected = 9 if wc else 6
    if len(heaps) != expected:
        raise RuntimeError(f"expected {expected} measured returns: {heaps}")
    for allocated, freed, live, peak, mapped, errors in heaps:
        if (allocated != freed or int(allocated) == 0 or int(live) or int(errors)
                or int(peak) == 0 or int(mapped) > 65536):
            raise RuntimeError(f"heap imbalance: {heaps}")
    print("Heap allocations and peak bytes:", [(h[0], h[3]) for h in heaps])


# ====== boot ======

def boot(args, folder, disk):
    folder.mkdir(parents=True)
    esp = folder / "esp/EFI/BOOT"
    esp.mkdir(parents=True)
    source = args.template / "esp/EFI/BOOT"
    for name in ("BOOTX64.EFI", "boot-check.txt", "boot.cfg"):
        shutil.copyfile(source / name, esp / name)
    kernel = (args.production / "kernel.elf").read_bytes()
    (esp / "kernel.elf").write_bytes(kernel)
    digest = hashlib.sha256(kernel).hexdigest().upper()
    (esp / "kernel.sha256").write_bytes(f"{digest}  kernel.elf\r\n".encode())
    (folder / "vblk.img").write_bytes(disk)
    share = args.qemu / "share"
    shutil.copyfile(share / "edk2-i386-vars.fd", folder / "vars.fd")
    serial = folder / "serial.log"
    command = [
        args.qemu / "qemu-system-x86_64.exe", "-machine", "q35", "-cpu", "max",
        "-accel", "tcg", "-m", "128", "-smp", "4", "-net", "none", "-vga", "std",
        "-display", "none", "-monitor", "stdio", "-serial", "file:serial.log", "-no-reboot",
        "-drive", f"if=pflash,format=raw,readonly=on,file={share.as_posix()}/edk2-x86_64-code.fd",
        "-drive", "if=pflash,format=raw,file=vars.fd",
        "-drive", "format=raw,file=fat:rw:esp",
        "-drive", "if=none,id=vblk0,format=raw,file=vblk.img",
        "-device", "virtio-blk-pci,drive=vblk0,disable-legacy=on",
    ]
    with subprocess.Popen(command, cwd=folder, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL) as vm:
        try:
            deadline = time.monotonic() + 90
            while vm.poll() is None and time.monotonic() < deadline:
                log = serial.read_bytes().decode("ascii", "replace") if serial.exists() else ""
                if "KERNEL_SMP_PANIC_HALTED" in log:
                    raise RuntimeError(f"kernel panic: {serial}")
                if MARKERS[-1] in log:
                    markers = MARKERS + WC_MARKERS if args.wc else MARKERS
                    missing = [marker for marker in markers if log.count(marker) != 1]
                    for marker, count in (("HPL_CLICK 1", 6), ("HPL_CLOSE_OK", 5)):
                        if log.count(marker) != count:
                            missing.append(marker)
                    if missing:
                        raise RuntimeError(f"missing or repeated markers: {missing}")
                    check_resources(log, args.measure_heap, args.wc)
                    print(folder.name, "PASS", digest, serial)
                    return
                time.sleep(0.25)
            raise RuntimeError(f"boot incomplete: {serial}")
        finally:
            if vm.poll() is None:
                try:
                    vm.communicate(b"quit\n", timeout=5)
                except subprocess.TimeoutExpired:
                    vm.kill()
                    vm.wait()


# ====== main ======

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("template", "production", "hpl", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--wc", action="store_true", help="run the HPL text utility")
    parser.add_argument("--measure-heap", action="store_true")
    parser.add_argument("--qemu", type=Path, default=Path(r"C:\Program Files\qemu"))
    args = parser.parse_args()
    disk = pack_disk(args.template, args.production, args.hpl, args.wc)
    for index in range(1, 4):
        boot(args, args.output / f"boot-{index}", disk)


if __name__ == "__main__":
    main()
