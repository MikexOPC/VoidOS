"""Build the self-hosted HPL calculator as a VoidOS Ring 3 ELF64 PIE."""

import argparse
import shutil
import subprocess
from pathlib import Path

from cpp_userspace import find_clang_pair, find_rust_lld, libc_includes


# ====== ensure_self_host ======

def ensure_self_host(root: Path, work: Path) -> Path:
    self_exe = work / "hplc_self.exe"
    if self_exe.is_file():
        return self_exe
    stage0 = root / "HPL" / "target" / "debug" / "hplc.exe"
    if not stage0.is_file():
        subprocess.run(
            ["cargo", "build", "--manifest-path", str(root / "HPL" / "Cargo.toml")],
            check=True,
        )
    subprocess.run(
        [str(stage0), "build", "--no-opt", "-o", str(self_exe), str(root / "HPL" / "self_host" / "hplc.hpl")],
        check=True,
    )
    if not self_exe.is_file():
        raise RuntimeError(f"failed to produce {self_exe}")
    return self_exe


# ====== compile_unit ======

def compile_unit(tool: str, flags: list[str], source: Path, output: Path) -> Path:
    subprocess.run([tool, *flags, "-c", str(source), "-o", str(output)], check=True)
    return output


# ====== main ======

def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("build_dir", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    root = args.repo.resolve()
    work = args.build_dir.resolve() / "hpl-calc"
    work.mkdir(parents=True, exist_ok=True)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    font_src = root / "arch" / "x86" / "kernel" / "drivers" / "video" / "framebuffer" / "font" / "source" / "CascadiaMono-Regular.ttf"
    font_dst = args.output.parent / "default.ttf"
    if not font_src.is_file():
        raise RuntimeError(f"missing font source {font_src}")
    if not font_dst.is_file() or font_dst.stat().st_size != font_src.stat().st_size:
        shutil.copyfile(font_src, font_dst)

    self_exe = ensure_self_host(root, work)
    ir_prefix = work / "calc_out"
    ir_file = work / "calc_out.ll"
    if ir_file.is_file():
        ir_file.unlink()

    subprocess.run(
        [str(self_exe), str(args.source.resolve()), str(ir_prefix)],
        cwd=str(root / "HPL"),
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if not ir_file.is_file():
        raise RuntimeError("hplc_self.exe did not emit calc_out.ll")
    ir_text = ir_file.read_text(encoding="utf-8")
    if "define i32 @main(" not in ir_text:
        raise RuntimeError("calc_out.ll missing main definition")

    cc, cxx = find_clang_pair()
    lld = find_rust_lld()
    libc = root / "userspace" / "libc"
    port = root / "userspace" / "hpl"
    runtime = root / "HPL" / "self_host" / "runtime"
    flags = [
        "--target=x86_64-unknown-none-elf", "-ffreestanding", "-fno-builtin",
        "-fPIC", "-O2", "-Wall", "-Wextra", "-Werror",
        f"-I{runtime}",
    ]
    c_flags = [*flags, *libc_includes(libc, cxx=False)]
    cxx_flags = [*flags, *libc_includes(libc, cxx=True), "-std=c++17", "-fno-exceptions", "-fno-rtti"]

    objects: list[Path] = []
    app_obj = work / "calculator.o"
    subprocess.run(
        [cc, "--target=x86_64-unknown-none-elf", "-ffreestanding", "-fno-builtin",
         "-fPIC", "-O2", "-Wno-override-module", "-c", str(ir_file), "-o", str(app_obj)],
        check=True,
    )
    objects.append(app_obj)

    asm_src = libc / "sys" / "crt0.S"
    objects.append(compile_unit(cc, c_flags, asm_src, work / "crt0.o"))

    c_sources = [
        *(libc / "sys" / f"{name}.c" for name in ("syscall", "pthread", "dirent", "env", "net", "posix_ext")),
        *(libc / "core" / f"{name}.c" for name in ("string", "malloc", "stdio", "file", "math")),
        port / "hpl_runtime_voidos.c",
        port / "hpl_font_voidos.c",
    ]
    for src in c_sources:
        objects.append(compile_unit(cc, [*c_flags, "-std=c11"], src, work / f"{src.stem}.o"))

    cxx_sources = [
        libc / "gui" / "gui.cpp",
        port / "hpl_platform_voidos.cpp",
    ]
    for src in cxx_sources:
        objects.append(
            compile_unit(cxx, cxx_flags, src, work / f"{src.stem}.o")
        )

    subprocess.run(
        [
            str(lld), "-flavor", "gnu", "-pie", "--no-dynamic-linker",
            "-T", str(libc / "sys" / "link-cpp.ld"), "-z", "max-page-size=4096",
            "-e", "hpl_entry", "--build-id=none", "--no-undefined",
            *(str(obj) for obj in objects),
            "-o", str(args.output.resolve()),
        ],
        check=True,
    )


if __name__ == "__main__":
    main()
