"""Build Stage 0 HPL or LLVM IR as a VoidOS userspace ELF64 PIE."""

import argparse
import hashlib
import os
import re
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from cpp_userspace import find_clang_pair, find_rust_lld, libc_includes, write_compile_commands


# ====== emit_ir ======

def emit_ir(standard: Path, source: Path, compiler: Path, directory: Path) -> Path:
    if source.suffix.lower() == ".ll":
        ir = source
    elif source.suffix.lower() == ".hpl":
        ir = directory / "program.ll"
        result = subprocess.run(
            [compiler, "build", "--emit-llvm", "-o", ir, source],
            env={**os.environ, "HPL_STD_ROOT": str(standard)},
            stdout=subprocess.PIPE, check=True,
        )
        if not ir.is_file():
            ir.write_bytes(result.stdout)
    else:
        raise ValueError("expected .hpl or .ll")

    if b"%hpl.string = type { ptr, ptr }" not in ir.read_bytes():
        raise ValueError("expected Stage 0 HPL string ABI")
    return ir


# ====== runtime_signatures ======

def runtime_signatures(ir, kind):
    signatures = {}
    pattern = rf"^{kind} (.+?) @(hpl_\w+)\((.*)\)"
    for match in re.finditer(pattern, ir, re.MULTILINE):
        result, name, args = match.groups()
        params = tuple(arg.split()[0] for arg in args.split(",")) if args else ()
        signatures[name] = (result.split()[-1], params)
    return signatures


# ====== verify_runtime ======

def verify_runtime(ir, commands):
    program = ir.read_text(encoding="utf-8")
    expected = runtime_signatures(program, "declare")
    implemented = {}
    for entry in commands:
        if Path(entry["file"]).name == "hpl_font_voidos.c":
            continue
        compiler = entry["arguments"][:-4]
        result = subprocess.run(
            [*compiler, "-O0", "-S", "-emit-llvm", entry["file"], "-o", "-"],
            stdout=subprocess.PIPE, check=True, encoding="utf-8",
        )
        implemented.update(runtime_signatures(result.stdout, "define"))

    checked = 0
    for name, signature in expected.items():
        if name.startswith("hpl_ui_") and name not in implemented:
            if not re.search(rf"\bcall\b[^\n]*@{name}\(", program):
                continue
        if implemented.get(name) != signature:
            raise ValueError(
                f"{name}: Stage 0 expects {signature}, VoidOS exports {implemented.get(name)}"
            )
        checked += 1
    print(f"Stage 0: {checked} LLVM signatures checked")


# ====== compile_object ======

def compile_object(tool, flags, source, cache, headers):
    command = [tool, *flags, "-c", str(source)]
    digest = hashlib.sha256(headers)
    digest.update(repr(command).encode())
    digest.update(source.read_bytes())
    digest.update(str(Path(tool).stat().st_mtime_ns).encode())
    obj = cache / (source.stem + "-" + digest.hexdigest() + ".o")
    if not obj.exists():
        with TemporaryDirectory(dir=cache) as tmp:
            output = Path(tmp) / "unit.o"
            subprocess.run([*command, "-o", output], check=True)
            output.replace(obj)
    return obj


# ====== main ======

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("repo", "build_dir", "source", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--compiler", type=Path)
    parser.add_argument("--ui", action="store_true", help="link VoidOS GUI and HPL TTF")
    parser.add_argument("--check-abi", action="store_true", help="compare LLVM return and parameter types")
    parser.add_argument("--measure-heap", action="store_true", help="link the Ring 3 heap observer")
    parser.add_argument("--text-files-only", action="store_true", help="reject NUL in file_read")
    args = parser.parse_args()
    root = args.repo.resolve()
    libc = root / "userspace/libc"
    port = root / "userspace/hpl"
    runtime = root / "HPL/self_host/runtime"
    compiler = args.compiler or root / "HPL/target/debug/hplc.exe"
    cache = args.build_dir.resolve() / "hpl-obj"
    cache.mkdir(parents=True, exist_ok=True)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    cc, cxx = find_clang_pair()
    flags = [
        "--target=x86_64-unknown-none-elf", "-ffreestanding", "-fno-builtin",
        "-fPIC", "-O2", "-Wall", "-Wextra", "-Werror",
    ]
    sources = [
        libc / "sys/crt0.S",
        *(libc / f"sys/{name}.c" for name in (
            "syscall", "pthread", "dirent", "env", "net", "posix_ext",
        )),
        *(libc / f"core/{name}.c" for name in (
            "string", "malloc", "stdio", "file", "math",
        )),
        port / "hpl_runtime_voidos.c",
    ]
    if args.measure_heap:
        sources.append(root / "test/userspace/libc/heap_observer.c")
    ui_sources = [
        libc / "gui/gui.cpp", port / "hpl_platform_voidos.cpp",
        port / "hpl_font_voidos.c",
    ]

    digest = hashlib.sha256()
    if args.ui:
        digest.update((runtime / "hpl_ttf.c").read_bytes())
    for folder in (libc, port, runtime):
        for header in sorted(folder.rglob("*")):
            if header.suffix in (".h", ".hpp", ".inl"):
                digest.update(str(header).encode())
                digest.update(header.read_bytes())

    with TemporaryDirectory(dir=cache) as tmp:
        ir = emit_ir(root / "HPL/std", args.source.resolve(), compiler.resolve(), Path(tmp))
        app = Path(tmp) / "program.o"
        subprocess.run([
            cc, *flags, "-Wno-override-module", "-c", ir, "-o", app,
        ], check=True)
        objects = []
        commands = []
        editor_commands = []
        for source in sources + ui_sources:
            tool = cc
            options = flags + libc_includes(libc, cxx=source.suffix == ".cpp")
            options.append(f"-I{runtime}")
            if args.text_files_only and source.name == "hpl_runtime_voidos.c":
                options.append("-DHPL_TEXT_FILES_ONLY=1")
            if source.suffix == ".cpp":
                tool = cxx
                options.extend(["-std=c++17", "-fno-exceptions", "-fno-rtti"])
            elif source.suffix == ".c":
                options.append("-std=c11")
            if source.suffix in (".c", ".cpp"):
                editor_commands.append({
                    "directory": str(root),
                    "file": str(source),
                    "arguments": [tool, *options, "-c", str(source)],
                })
            if source in ui_sources and not args.ui:
                continue
            obj = compile_object(tool, options, source, cache, digest.digest())
            objects.append(obj)
            if source.parent == port:
                commands.append({
                    "directory": str(root),
                    "file": str(source),
                    "arguments": [tool, *options, "-c", str(source), "-o", str(obj)],
                })

        if args.check_abi:
            verify_runtime(ir, commands)

        subprocess.run([
            find_rust_lld(), "-flavor", "gnu", "-pie", "--no-dynamic-linker",
            "-T", libc / "sys/link-cpp.ld", "-z", "max-page-size=4096",
            *(["--wrap=main"] if args.measure_heap else []),
            "-e", "hpl_entry" if args.ui else "hpl_console_entry",
            "--build-id=none", "--no-undefined", *objects, app, "-o", args.output,
        ], check=True)
        write_compile_commands(cache.parent, editor_commands)


if __name__ == "__main__":
    main()
