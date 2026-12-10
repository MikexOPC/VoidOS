extern crate void_security;

use void_security::crc32::{Crc32, checksum};

// ====== vettori standard IEEE 802.3 / ISO 3309 ======

#[test]
fn standard_check_value_123456789() {
    assert_eq!(checksum(b"123456789"), 0xCBF4_3926);
}

#[test]
fn empty_and_zero_buffers() {
    assert_eq!(checksum(b""), 0x0000_0000);
    assert_eq!(checksum(&[0u8; 32]), 0x190A_55AD);
}

#[test]
fn streaming_matches_one_shot() {
    let payload = b"VoidOS-GPT-integrity-verification-payload-2026";
    let expected = checksum(payload);
    for split in 0..=payload.len() {
        let mut crc = Crc32::new();
        crc.update(&payload[..split]);
        crc.update(&payload[split..]);
        assert_eq!(crc.finalize(), expected);
    }
}

#[test]
fn detects_any_single_bit_flip() {
    let mut data = *b"EFI PART\x00\x00\x01\x00\x5c\x00\x00\x00";
    let baseline = checksum(&data);
    for byte_idx in 0..data.len() {
        for bit in 0..8u8 {
            data[byte_idx] ^= 1u8 << bit;
            assert_ne!(checksum(&data), baseline);
            data[byte_idx] ^= 1u8 << bit;
        }
    }
}
