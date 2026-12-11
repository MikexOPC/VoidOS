#![cfg_attr(not(test), no_std)]

// FIPS PUB 180-4, Section 6.2 (SHA-256): initial hash values H0..H7 and round constants K0..K63.
const H_INIT: [u32; 8] = [
    0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
];

const K: [u32; 64] = [
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
];

const LIFECYCLE_PROFILE_ORDINARY: u16 = 1;
const LIFECYCLE_PROFILE_SAFE: u16 = 2;

// ====== compress_block ======

fn compress_block(state: &mut [u32; 8], block: &[u8; 64]) {
    let mut w = [0u32; 64];
    for i in 0..16 {
        let off = i * 4;
        w[i] = u32::from_be_bytes([block[off], block[off + 1], block[off + 2], block[off + 3]]);
    }
    for i in 16..64 {
        let s0 = w[i - 15].rotate_right(7) ^ w[i - 15].rotate_right(18) ^ (w[i - 15] >> 3);
        let s1 = w[i - 2].rotate_right(17) ^ w[i - 2].rotate_right(19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16].wrapping_add(s0).wrapping_add(w[i - 7]).wrapping_add(s1);
    }

    let [mut a, mut b, mut c, mut d, mut e, mut f, mut g, mut h] = *state;
    for i in 0..64 {
        let s1 = e.rotate_right(6) ^ e.rotate_right(11) ^ e.rotate_right(25);
        let ch = (e & f) ^ ((!e) & g);
        let temp1 = h.wrapping_add(s1).wrapping_add(ch).wrapping_add(K[i]).wrapping_add(w[i]);
        let s0 = a.rotate_right(2) ^ a.rotate_right(13) ^ a.rotate_right(22);
        let maj = (a & b) ^ (a & c) ^ (b & c);
        let temp2 = s0.wrapping_add(maj);

        h = g;
        g = f;
        f = e;
        e = d.wrapping_add(temp1);
        d = c;
        c = b;
        b = a;
        a = temp1.wrapping_add(temp2);
    }

    state[0] = state[0].wrapping_add(a);
    state[1] = state[1].wrapping_add(b);
    state[2] = state[2].wrapping_add(c);
    state[3] = state[3].wrapping_add(d);
    state[4] = state[4].wrapping_add(e);
    state[5] = state[5].wrapping_add(f);
    state[6] = state[6].wrapping_add(g);
    state[7] = state[7].wrapping_add(h);
}

// ====== sha256_bytes ======

pub fn sha256_bytes(data: &[u8]) -> [u8; 32] {
    let mut state = H_INIT;
    let mut offset = 0usize;
    while offset + 64 <= data.len() {
        let mut block = [0u8; 64];
        let mut j = 0usize;
        while j < 64 {
            if let Some(&b) = data.get(offset + j) {
                block[j] = b;
            }
            j += 1;
        }
        compress_block(&mut state, &block);
        offset += 64;
    }

    let mut tail = [0u8; 64];
    let rem = data.len() - offset;
    let mut j = 0usize;
    while j < rem {
        if let (Some(dst), Some(&src)) = (tail.get_mut(j), data.get(offset + j)) {
            *dst = src;
        }
        j += 1;
    }
    if let Some(slot) = tail.get_mut(rem) {
        *slot = 0x80;
    }
    if rem >= 56 {
        compress_block(&mut state, &tail);
        tail = [0u8; 64];
    }
    let bit_len = (data.len() as u64).wrapping_mul(8);
    let len_bytes = bit_len.to_be_bytes();
    let mut k = 0usize;
    while k < 8 {
        tail[56 + k] = len_bytes[k];
        k += 1;
    }
    compress_block(&mut state, &tail);

    let mut out = [0u8; 32];
    for (i, word) in state.iter().enumerate() {
        let b = word.to_be_bytes();
        out[i * 4] = b[0];
        out[i * 4 + 1] = b[1];
        out[i * 4 + 2] = b[2];
        out[i * 4 + 3] = b[3];
    }
    out
}

// ====== hex_nibble ======

fn hex_nibble(b: u8) -> Option<u8> {
    match b {
        b'0'..=b'9' => Some(b - b'0'),
        b'a'..=b'f' => Some(b - b'a' + 10),
        b'A'..=b'F' => Some(b - b'A' + 10),
        _ => None,
    }
}

// ====== verify_manifest_slice ======

pub fn verify_manifest_slice(computed: &[u8; 32], manifest: &[u8]) -> bool {
    let mut start = 0usize;
    while let Some(&c) = manifest.get(start) {
        if c == b' ' || c == b'\t' || c == b'\r' || c == b'\n' {
            start += 1;
        } else {
            break;
        }
    }
    let Some(hex_part) = manifest.get(start..start + 64) else {
        return false;
    };
    if let Some(&after) = manifest.get(start + 64) {
        if after != b' ' && after != b'\t' && after != b'\r' && after != b'\n' {
            return false;
        }
    }
    let mut expected = [0u8; 32];
    for i in 0..32 {
        let Some(&hi_c) = hex_part.get(i * 2) else { return false; };
        let Some(&lo_c) = hex_part.get(i * 2 + 1) else { return false; };
        let (Some(hi), Some(lo)) = (hex_nibble(hi_c), hex_nibble(lo_c)) else {
            return false;
        };
        expected[i] = (hi << 4) | lo;
    }
    let mut diff = 0u8;
    for i in 0..32 {
        diff |= computed[i] ^ expected[i];
    }
    diff == 0
}

// ====== trim_ascii ======

fn trim_ascii(mut s: &[u8]) -> &[u8] {
    while let Some(&first) = s.first() {
        if first == b' ' || first == b'\t' || first == b'\r' {
            s = s.get(1..).unwrap_or(&[]);
        } else {
            break;
        }
    }
    while let Some(&last) = s.last() {
        if last == b' ' || last == b'\t' || last == b'\r' {
            let n = s.len().saturating_sub(1);
            s = s.get(..n).unwrap_or(&[]);
        } else {
            break;
        }
    }
    s
}

// ====== parse_boot_cfg_slice ======

pub fn parse_boot_cfg_slice(cfg: &[u8]) -> Option<(u16, u16)> {
    if cfg.len() > 1024 {
        return None;
    }
    let mut profile = LIFECYCLE_PROFILE_ORDINARY;
    let mut max_weight: u16 = 4;
    let mut explicit_weight = false;

    for raw_line in cfg.split(|&b| b == b'\n') {
        let line = trim_ascii(raw_line);
        if line.is_empty() || line.first() == Some(&b'#') {
            continue;
        }
        let mut eq_pos = None;
        for (idx, &ch) in line.iter().enumerate() {
            if ch == b'=' {
                eq_pos = Some(idx);
                break;
            }
        }
        let eq = eq_pos?;
        let key = trim_ascii(line.get(..eq)?);
        let val = trim_ascii(line.get(eq + 1..)?);
        if key == b"mode" {
            if val == b"ordinary" {
                profile = LIFECYCLE_PROFILE_ORDINARY;
            } else if val == b"safe" {
                profile = LIFECYCLE_PROFILE_SAFE;
            } else {
                return None;
            }
        } else if key == b"max_weight" {
            if val.len() != 1 {
                return None;
            }
            let digit = *val.first()?;
            if !(b'1'..=b'4').contains(&digit) {
                return None;
            }
            max_weight = u16::from(digit - b'0');
            explicit_weight = true;
        } else {
            return None;
        }
    }
    if profile == LIFECYCLE_PROFILE_SAFE && !explicit_weight {
        max_weight = 2;
    }
    Some((profile, max_weight))
}

// ====== FFI exports ======

#[unsafe(no_mangle)]
pub extern "C" fn boot_sha256_compute(data: *const u8, len: u64, out_digest: *mut u8) -> u32 {
    if out_digest.is_null() || (data.is_null() && len != 0) || len > (64 * 1024 * 1024) {
        return 0;
    }
    let slice = if len == 0 {
        &[]
    } else {
        unsafe { core::slice::from_raw_parts(data, len as usize) }
    };
    let digest = sha256_bytes(slice);
    let out = unsafe { core::slice::from_raw_parts_mut(out_digest, 32) };
    let mut i = 0usize;
    while i < 32 {
        out[i] = digest[i];
        i += 1;
    }
    1
}

#[unsafe(no_mangle)]
pub extern "C" fn boot_sha256_verify_manifest(
    computed_digest: *const u8,
    manifest: *const u8,
    manifest_len: u64,
) -> u32 {
    if computed_digest.is_null() || manifest.is_null() || manifest_len < 64 || manifest_len > 512 {
        return 0;
    }
    let mut computed = [0u8; 32];
    let src = unsafe { core::slice::from_raw_parts(computed_digest, 32) };
    let mut i = 0usize;
    while i < 32 {
        computed[i] = src[i];
        i += 1;
    }
    let m = unsafe { core::slice::from_raw_parts(manifest, manifest_len as usize) };
    if verify_manifest_slice(&computed, m) { 1 } else { 0 }
}

#[unsafe(no_mangle)]
pub extern "C" fn boot_cfg_parse(
    cfg: *const u8,
    cfg_len: u64,
    profile_out: *mut u16,
    max_weight_out: *mut u16,
) -> u32 {
    if profile_out.is_null() || max_weight_out.is_null() || (cfg.is_null() && cfg_len != 0) || cfg_len > 1024 {
        return 0;
    }
    let slice = if cfg_len == 0 {
        &[]
    } else {
        unsafe { core::slice::from_raw_parts(cfg, cfg_len as usize) }
    };
    match parse_boot_cfg_slice(slice) {
        Some((p, w)) => {
            unsafe {
                *profile_out = p;
                *max_weight_out = w;
            }
            1
        }
        None => 0,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn fips_180_4_sha256_vectors() {
        let d_empty = sha256_bytes(b"");
        assert!(verify_manifest_slice(
            &d_empty,
            b"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\n"
        ));

        let d_abc = sha256_bytes(b"abc");
        assert!(verify_manifest_slice(
            &d_abc,
            b"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad  kernel.elf\r\n"
        ));

        let d_56 = sha256_bytes(b"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq");
        assert!(verify_manifest_slice(
            &d_56,
            b"248D6A61D20638B8E5C026930C3E6039A33CE45964FF2167F6ECEDD419DB06C1"
        ));

        // 1-bit flip must fail.
        assert!(!verify_manifest_slice(
            &d_abc,
            b"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ac  kernel.elf\n"
        ));
        // Truncated or trailing hex char must fail.
        assert!(!verify_manifest_slice(&d_abc, b"ba7816bf"));
        assert!(!verify_manifest_slice(
            &d_abc,
            b"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad0\n"
        ));
    }

    #[test]
    fn boot_cfg_parsing_positive_and_negative() {
        assert_eq!(parse_boot_cfg_slice(b""), Some((LIFECYCLE_PROFILE_ORDINARY, 4)));
        assert_eq!(parse_boot_cfg_slice(b"# comment\r\nmode=safe\r\n"), Some((LIFECYCLE_PROFILE_SAFE, 2)));
        assert_eq!(parse_boot_cfg_slice(b"mode = safe\nmax_weight = 3\n"), Some((LIFECYCLE_PROFILE_SAFE, 3)));
        assert_eq!(parse_boot_cfg_slice(b"mode=ordinary\nmax_weight=4\n"), Some((LIFECYCLE_PROFILE_ORDINARY, 4)));
        assert_eq!(parse_boot_cfg_slice(b"mode=unknown\n"), None);
        assert_eq!(parse_boot_cfg_slice(b"max_weight=9\n"), None);
        assert_eq!(parse_boot_cfg_slice(b"badkey=1\n"), None);
        assert_eq!(parse_boot_cfg_slice(b"no_equals_sign\n"), None);
    }
}
