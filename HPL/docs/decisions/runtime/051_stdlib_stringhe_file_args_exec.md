# 051 — Standard library v0.1: stringhe, argomenti CLI, File I/O e processi

## Contesto
Per scrivere utility reali da terminale e il futuro compilatore HPL self-hosted (Tappa 2 dei 5 mattoni), HPL ha bisogno di manipolare stringhe, leggere gli argomenti della riga di comando, leggere/scrivere file e avviare tool esterni (es. `clang`).

## Opzioni studiate (3 linguaggi)
- **C (`libc`)**: `strlen`, `fopen`/`fread`/`fwrite`, `argv`, `system`; potente ma privo di limiti di memoria, soggetto a buffer overflow e null-terminator dimenticati.
- **Rust (`std`)**: `str::len`, `as_bytes`, slicing controllato, `std::env::args`, `std::fs::read_to_string`/`write`, `std::process::Command`; sicuro sui limiti e sugli errori.
- **Zig (`std`)**: allocatore esplicito e limiti di dimensione obbligatori su `readFileAlloc` per prevenire esaurimento memoria su file enormi.

## Decisione
Aggiungere 11 funzioni integrate tipizzate (senza nuova sintassi nel core):

1. **Stringhe** (`run-ir`, CFG e backend nativo LLVM, con RC e quota `1 MiB`):
   - `str_len(string): int`
   - `str_byte_at(string, int): u8` (controllo indice `0 <= i < len`)
   - `str_slice(string, int, int): string` (controllo `0 <= start <= end <= len` e confini UTF-8)
   - `str_concat(string, string): string` (controllo quota testo `1 MiB`)
   - `int_to_str(int): string`
2. **Argomenti CLI**:
   - `arg_count(): int`
   - `arg_get(int): string` (controllo indice `0 <= i < arg_count()`)
3. **File I/O e processi** (eseguibili nativi `hplc build`, con limiti espliciti):
   - `file_exists(string): bool`
   - `file_read(string): string` (limite esplicito `1 MiB` sulla quota testo)
   - `file_write(string, string): bool` (restituisce `false` se la scrittura fallisce, senza trap)
   - `sys_exec(string): int` (restituisce il codice di uscita del comando)

## Conseguenze
- Un programma HPL compilato nativamente puo' ora leggere un sorgente da CLI, analizzarlo byte per byte, generare codice/testo, scriverlo su disco e invocare `clang`.
- `run-ir` e il motore CFG mantengono la sandbox (niente accesso non controllato a filesystem/processi) mentre supportano pienamente tutte le operazioni pure sulle stringhe.
