"""Build a VoidOS Ring 3 C++17 ELF64 PIE binary against userspace/libc."""

import json
import os
import shutil
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory


def find_clang_pair() -> tuple[str, str]:
    candidates = [
        Path(r"C:\Program Files\LLVM\bin"),
        Path(r"C:\msys64\ucrt64\bin"),
    ]
    which_clang = shutil.which("clang")
    if which_clang:
        candidates.append(Path(which_clang).parent)

    for directory in candidates:
        cc = directory / "clang.exe"
        cxx = directory / "clang++.exe"
        if cc.is_file() and cxx.is_file():
            return str(cc), str(cxx)
    raise RuntimeError("clang.exe + clang++.exe not found")


def find_rust_lld() -> str:
    sysroot = subprocess.check_output(
        ["rustc", "--print", "sysroot"], text=True
    ).strip()
    rustlib = Path(sysroot) / "lib" / "rustlib"
    for candidate in rustlib.rglob("rust-lld.exe"):
        return str(candidate)
    raise RuntimeError("rust-lld.exe not found inside rustc sysroot")


def run(cmd: list[str]) -> None:
    res = subprocess.run(cmd)
    if res.returncode != 0:
        sys.exit(res.returncode)


# ====== write_compile_commands ======

def write_compile_commands(directory, entries):
    database = directory / "compile_commands.json"
    content = json.dumps(entries, indent=4) + "\n"
    if database.exists() and database.read_text(encoding="utf-8") == content:
        return
    with TemporaryDirectory(dir=directory) as tmp:
        output = Path(tmp) / database.name
        output.write_text(content, encoding="utf-8")
        output.replace(database)


# ====== libc_includes ======

def libc_includes(libc: Path, *, cxx: bool) -> list[str]:
    include = libc / "include"
    paths = [include, include / "posix", include / "runtime"]
    if cxx:
        paths.append(include / "c++")
    return [f"-I{path}" for path in paths]


# ====== main ======

def main() -> None:
    if len(sys.argv) != 5:
        print("usage: cpp_userspace.py <repo> <build_dir> <app_src> <out_elf>", file=sys.stderr)
        sys.exit(2)

    repo = Path(sys.argv[1])
    build_dir = Path(sys.argv[2])
    app_src = Path(sys.argv[3])
    out_elf = Path(sys.argv[4])

    cc, cxx = find_clang_pair()
    rlld = find_rust_lld()

    obj_dir = build_dir / "voidc-obj"
    obj_dir.mkdir(parents=True, exist_ok=True)

    libc = repo / "userspace" / "libc"
    common = [
        "--target=x86_64-unknown-none-elf",
        "-ffreestanding",
        "-fno-builtin",
        "-fPIC",
        "-O2",
        "-Wall",
        "-Wextra",
        "-Werror",
    ]
    cflags = common + libc_includes(libc, cxx=False) + ["-std=c11"]
    cxxflags = common + libc_includes(libc, cxx=True)
    cxxflags_rt = cxxflags + ["-std=c++17", "-fno-exceptions", "-funwind-tables"]
    cxxflags_app = cxxflags + ["-std=c++17", "-fexceptions", "-funwind-tables", "-ftls-model=local-exec"]

    sources: list[tuple[str, list[str], Path, Path]] = [
        (cc, common, libc / "sys" / "crt0.S", obj_dir / "crt0.o"),
        (cc, common, libc / "cxx" / "unwind_asm.S", obj_dir / "unwind_asm.o"),
        (cc, cflags, libc / "sys" / "syscall.c", obj_dir / "syscall.o"),
        (cc, cflags, libc / "core" / "string.c", obj_dir / "string.o"),
        (cc, cflags, libc / "core" / "malloc.c", obj_dir / "malloc.o"),
        (cc, cflags, libc / "core" / "stdio.c", obj_dir / "stdio.o"),
        (cc, cflags, libc / "core" / "file.c", obj_dir / "file.o"),
        (cc, cflags, libc / "core" / "math.c", obj_dir / "math.o"),
        (cc, cflags, libc / "sys" / "pthread.c", obj_dir / "pthread.o"),
        (cc, cflags, libc / "sys" / "dirent.c", obj_dir / "dirent.o"),
        (cc, cflags, libc / "sys" / "env.c", obj_dir / "env.o"),
        (cc, cflags, libc / "sys" / "net.c", obj_dir / "net.o"),
        (cc, cflags, libc / "sys" / "posix_ext.c", obj_dir / "posix_ext.o"),
        (cxx, cxxflags_rt, libc / "cxx" / "cxx_runtime.cpp", obj_dir / "cxx_runtime.o"),
        (cxx, cxxflags_rt, libc / "cxx" / "cxx_rtti.cpp", obj_dir / "cxx_rtti.o"),
        (cxx, cxxflags_rt, libc / "cxx" / "unwind_dwarf.cpp", obj_dir / "unwind_dwarf.o"),
        (cxx, cxxflags_rt, libc / "cxx" / "cxx_eh.cpp", obj_dir / "cxx_eh.o"),
        (cxx, cxxflags_app, libc / "gui" / "gui.cpp", obj_dir / "gui.o"),
        (cxx, cxxflags_app, app_src, obj_dir / f"{app_src.stem}.o"),
    ]

    objs: list[str] = []
    commands = []
    for compiler, flags, src, dst in sources:
        arguments = [compiler, *flags, "-c", str(src), "-o", str(dst)]
        run(arguments)
        if src.suffix in (".c", ".cpp"):
            commands.append({
                "directory": str(Path.cwd()),
                "file": str(src.resolve()),
                "arguments": arguments,
            })
        objs.append(str(dst))

    linker_script = str(libc / "sys" / "link-cpp.ld")
    run([
        rlld,
        "-flavor", "gnu",
        "-pie",
        "--no-dynamic-linker",
        "-T", linker_script,
        "-z", "max-page-size=4096",
        "--build-id=none",
        "--no-gc-sections",
        *objs,
        "-o", str(out_elf),
    ])
    write_compile_commands(obj_dir, commands)


if __name__ == "__main__":
    main()
