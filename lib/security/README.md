# lib/security (`void_security`)

Crate Rust `no_std`, panic-free, condiviso tra kernel e test host.

## Moduli (`lib/security/rust/`)
- `bounds.rs`: aritmetica e controllo intervalli senza overflow (FFI C `os_bounds_*`).
- `memory.rs`: azzeramento volatile con barriera (`wipe`, `Wiping<T>`) e confronto byte a tempo costante (`equal`).
- `entropy.rs`: health test continui NIST SP 800-90B §4.4 (RCT + APT, 1024 campioni di startup).
- `sha256.rs`: SHA-256 FIPS 180-4 con azzeramento di stato e schedule su `Drop`.
- `hmac.rs`: HMAC-SHA-256 FIPS 198-1 con verifica tramite `memory::equal`.
- `drbg.rs`: HMAC_DRBG SHA-256 NIST SP 800-90A Rev. 1 §10.1.2.
- `crc32.rs`: CRC-32 IEEE 802.3 / ISO 3309 / UEFI Spec 2.10 §5.3.2 (usato per intestazioni GPT).

## Test
Tutti i moduli sono eseguiti automaticamente in `test/meson.build` (suite `security_*`) e nella CI GitHub.
