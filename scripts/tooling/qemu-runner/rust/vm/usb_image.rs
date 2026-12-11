use std::fs;
use std::path::Path;

// UEFI Spec 2.10 §5.2.3 (Protective MBR) & §5.3.2 (GPT Header / Partition Entry Array).
pub const SECTOR_BYTES: usize = 512;
pub const TOTAL_SECTORS: usize = 131_072; // 64 MiB raw USB image
pub const PART_START_LBA: usize = 2_048;
pub const PART_END_LBA: usize = 131_038; // Leaves LBA 131039..131070 backup array + LBA 131071 backup header
pub const PART_SECTORS: usize = PART_END_LBA - PART_START_LBA + 1;
pub const GPT_ENTRY_COUNT: usize = 128;
pub const GPT_ENTRY_BYTES: usize = 128;

// UEFI Spec 2.10 §5.3.3: EFI System Partition Type GUID C12A7328-F81F-11D2-BA4B-00A0C93EC93B (mixed-endian).
pub const ESP_TYPE_GUID: [u8; 16] = [
    0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
    0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B,
];

const DISK_GUID: [u8; 16] = [
    0x56, 0x4F, 0x49, 0x44, 0x4F, 0x53, 0x01, 0x40,
    0x80, 0x01, 0x55, 0x53, 0x42, 0x44, 0x53, 0x4B,
];

const PART_GUID: [u8; 16] = [
    0x56, 0x4F, 0x49, 0x44, 0x45, 0x53, 0x02, 0x40,
    0x80, 0x02, 0x55, 0x53, 0x42, 0x45, 0x53, 0x50,
];

const USER_BINARIES: [(&[u8; 11], &str); 9] = [
    (b"INIT    ELF", "user-init.elf"),
    (b"BRIDGE  ELF", "user-bridge.elf"),
    (b"WORKER  ELF", "user-worker.elf"),
    (b"SH      ELF", "user-sh.elf"),
    (b"UI      ELF", "user-ui.elf"),
    (b"TERMINALELF", "user-terminal.elf"),
    (b"SYSMON  ELF", "user-sysmon.elf"),
    (b"FILES   ELF", "user-files.elf"),
    (b"CPPPROBEELF", "user-cpp-probe.elf"),
];

// ====== crc32_ieee ======

pub fn crc32_ieee(data: &[u8]) -> u32 {
    let mut crc: u32 = 0xFFFF_FFFF;
    for &byte in data {
        crc ^= byte as u32;
        for _ in 0..8 {
            let mask = (crc & 1).wrapping_neg();
            crc = (crc >> 1) ^ (0xEDB8_8320 & mask);
        }
    }
    !crc
}

// ====== lfn_checksum ======

fn lfn_checksum(short_name: &[u8; 11]) -> u8 {
    let mut sum: u8 = 0;
    for &b in short_name {
        sum = sum.rotate_right(1).wrapping_add(b);
    }
    sum
}

// ====== write_lfn_entry ======

fn write_lfn_entry(buf: &mut [u8], offset: usize, seq: u8, name_utf16: &[u16], checksum: u8) {
    buf[offset] = seq;
    buf[offset + 11] = 0x0F; // ATTR_LONG_NAME
    buf[offset + 12] = 0;
    buf[offset + 13] = checksum;
    buf[offset + 26] = 0;
    buf[offset + 27] = 0;

    let slots: [usize; 13] = [1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30];
    for (idx, &pos) in slots.iter().enumerate() {
        let code: u16 = if idx < name_utf16.len() {
            name_utf16[idx]
        } else if idx == name_utf16.len() {
            0x0000
        } else {
            0xFFFF
        };
        buf[offset + pos..offset + pos + 2].copy_from_slice(&code.to_le_bytes());
    }
}

// ====== fat32_write_entry ======

fn fat32_write_entry(buf: &mut [u8], offset: usize, name_83: &[u8; 11], attr: u8, cluster: u32, size: u32) {
    buf[offset..offset + 11].copy_from_slice(name_83);
    buf[offset + 11] = attr;
    buf[offset + 20..offset + 22].copy_from_slice(&((cluster >> 16) as u16).to_le_bytes());
    buf[offset + 26..offset + 28].copy_from_slice(&(cluster as u16).to_le_bytes());
    buf[offset + 28..offset + 32].copy_from_slice(&size.to_le_bytes());
}

// ====== fat32_set_fat ======

fn fat32_set_fat(part: &mut [u8], rsvd_sectors: usize, fat_sectors: usize, cluster: u32, value: u32) {
    for fat_idx in 0..2usize {
        let off = (rsvd_sectors + fat_idx * fat_sectors) * SECTOR_BYTES + (cluster as usize) * 4;
        part[off..off + 4].copy_from_slice(&value.to_le_bytes());
    }
}

// ====== fat32_alloc_file ======

fn fat32_alloc_file(
    part: &mut [u8],
    rsvd_sectors: usize,
    fat_sectors: usize,
    data_start_sector: usize,
    next_cluster: &mut u32,
    max_cluster: u32,
    data: &[u8],
) -> Result<u32, String> {
    if data.is_empty() {
        return Ok(0);
    }
    let clusters_needed = data.len().div_ceil(SECTOR_BYTES) as u32;
    let first = *next_cluster;
    if first.checked_add(clusters_needed).is_none_or(|end| end > max_cluster) {
        return Err("USB FAT32 partition out of clusters".to_string());
    }
    for i in 0..clusters_needed {
        let c = first + i;
        let next = if i + 1 < clusters_needed { c + 1 } else { 0x0FFF_FFFF };
        fat32_set_fat(part, rsvd_sectors, fat_sectors, c, next);
        let src_start = (i as usize) * SECTOR_BYTES;
        let src_end = (src_start + SECTOR_BYTES).min(data.len());
        let dst = (data_start_sector + (c as usize - 2)) * SECTOR_BYTES;
        part[dst..dst + (src_end - src_start)].copy_from_slice(&data[src_start..src_end]);
    }
    *next_cluster += clusters_needed;
    Ok(first)
}

// ====== build_esp_fat32 ======

fn build_esp_fat32(
    loader: &[u8],
    kernel: &[u8],
    user_bins: &[(&[u8; 11], &[u8])],
) -> Result<Vec<u8>, String> {
    const RSVD_SECTORS: usize = 32;
    const FAT_SECTORS: usize = 1_008; // Covers up to 129,024 clusters
    const DATA_START_SECTOR: usize = RSVD_SECTORS + 2 * FAT_SECTORS;
    let max_cluster = (PART_SECTORS - DATA_START_SECTOR) as u32 + 2;

    let mut part = vec![0u8; PART_SECTORS * SECTOR_BYTES];

    // FAT32 BPB (Microsoft FAT32 File System Specification).
    part[0] = 0xEB;
    part[1] = 0x58;
    part[2] = 0x90;
    part[3..11].copy_from_slice(b"VOIDOS  ");
    part[11..13].copy_from_slice(&(SECTOR_BYTES as u16).to_le_bytes());
    part[13] = 1; // 1 sector per cluster (512 B)
    part[14..16].copy_from_slice(&(RSVD_SECTORS as u16).to_le_bytes());
    part[16] = 2; // 2 FATs
    part[21] = 0xF8; // Fixed disk media
    part[24..26].copy_from_slice(&63u16.to_le_bytes());
    part[26..28].copy_from_slice(&255u16.to_le_bytes());
    part[28..32].copy_from_slice(&(PART_START_LBA as u32).to_le_bytes()); // BPB_HiddSec
    part[32..36].copy_from_slice(&(PART_SECTORS as u32).to_le_bytes());
    part[36..40].copy_from_slice(&(FAT_SECTORS as u32).to_le_bytes());
    part[44..48].copy_from_slice(&2u32.to_le_bytes()); // Root cluster = 2
    part[48..50].copy_from_slice(&1u16.to_le_bytes()); // FSInfo sector = 1
    part[50..52].copy_from_slice(&6u16.to_le_bytes()); // Backup boot sector = 6
    part[64] = 0x80;
    part[66] = 0x29;
    part[67..71].copy_from_slice(&0x564F_4944u32.to_le_bytes());
    part[71..82].copy_from_slice(b"VOIDOS USB ");
    part[82..90].copy_from_slice(b"FAT32   ");
    part[510] = 0x55;
    part[511] = 0xAA;

    // Backup boot sector at sector 6.
    let boot_copy = part[0..SECTOR_BYTES].to_vec();
    part[6 * SECTOR_BYTES..7 * SECTOR_BYTES].copy_from_slice(&boot_copy);

    // Reserve fixed directory clusters:
    // 2: "/", 3: "/EFI", 4: "/EFI/BOOT", 5: "/BIN", 6: "/ETC", 7: "/ETC/UI"
    fat32_set_fat(&mut part, RSVD_SECTORS, FAT_SECTORS, 0, 0x0FFF_FFF8);
    fat32_set_fat(&mut part, RSVD_SECTORS, FAT_SECTORS, 1, 0x0FFF_FFFF);
    for c in 2..=7u32 {
        fat32_set_fat(&mut part, RSVD_SECTORS, FAT_SECTORS, c, 0x0FFF_FFFF);
    }

    let mut next_cluster: u32 = 8;

    let hello = b"VoidOS FAT32 root ok\n";
    let theme_vss = b"accent=#3b82f6\nbg=#1e293b\ncard=#334155\nfg=#f8fafc\nmuted=#94a3b8\n";
    let boot_check = b"OS boot check\r\n";

    let hello_c = fat32_alloc_file(&mut part, RSVD_SECTORS, FAT_SECTORS, DATA_START_SECTOR, &mut next_cluster, max_cluster, hello)?;
    let theme_c = fat32_alloc_file(&mut part, RSVD_SECTORS, FAT_SECTORS, DATA_START_SECTOR, &mut next_cluster, max_cluster, theme_vss)?;
    let loader_c = fat32_alloc_file(&mut part, RSVD_SECTORS, FAT_SECTORS, DATA_START_SECTOR, &mut next_cluster, max_cluster, loader)?;
    let kernel_c = fat32_alloc_file(&mut part, RSVD_SECTORS, FAT_SECTORS, DATA_START_SECTOR, &mut next_cluster, max_cluster, kernel)?;
    let check_c = fat32_alloc_file(&mut part, RSVD_SECTORS, FAT_SECTORS, DATA_START_SECTOR, &mut next_cluster, max_cluster, boot_check)?;

    // Root directory "/" (cluster 2).
    let root_off = DATA_START_SECTOR * SECTOR_BYTES;
    fat32_write_entry(&mut part, root_off, b"VOIDOS USB ", 0x08, 0, 0);
    fat32_write_entry(&mut part, root_off + 32, b"EFI        ", 0x10, 3, 0);
    fat32_write_entry(&mut part, root_off + 64, b"HELLO   TXT", 0x20, hello_c, hello.len() as u32);
    fat32_write_entry(&mut part, root_off + 96, b"BIN        ", 0x10, 5, 0);
    fat32_write_entry(&mut part, root_off + 128, b"ETC        ", 0x10, 6, 0);

    // "/EFI" (cluster 3).
    let efi_off = (DATA_START_SECTOR + 1) * SECTOR_BYTES;
    fat32_write_entry(&mut part, efi_off, b".          ", 0x10, 3, 0);
    fat32_write_entry(&mut part, efi_off + 32, b"..         ", 0x10, 0, 0);
    fat32_write_entry(&mut part, efi_off + 64, b"BOOT       ", 0x10, 4, 0);

    // "/EFI/BOOT" (cluster 4): BOOTX64.EFI, KERNEL.ELF, boot-check.txt (with LFN entry).
    let boot_off = (DATA_START_SECTOR + 2) * SECTOR_BYTES;
    fat32_write_entry(&mut part, boot_off, b".          ", 0x10, 4, 0);
    fat32_write_entry(&mut part, boot_off + 32, b"..         ", 0x10, 3, 0);
    fat32_write_entry(&mut part, boot_off + 64, b"BOOTX64 EFI", 0x20, loader_c, loader.len() as u32);
    fat32_write_entry(&mut part, boot_off + 96, b"KERNEL  ELF", 0x20, kernel_c, kernel.len() as u32);
    let check_short: [u8; 11] = *b"BOOT-C~1TXT";
    let check_lfn: Vec<u16> = "boot-check.txt".encode_utf16().collect();
    // "boot-check.txt" is 14 UTF-16 chars -> 2 LFN entries (seq 0x42 for char 13, seq 0x01 for chars 0..12).
    let csum = lfn_checksum(&check_short);
    write_lfn_entry(&mut part, boot_off + 128, 0x42, &check_lfn[13..], csum);
    write_lfn_entry(&mut part, boot_off + 160, 0x01, &check_lfn[..13], csum);
    fat32_write_entry(&mut part, boot_off + 192, &check_short, 0x20, check_c, boot_check.len() as u32);

    // "/BIN" (cluster 5).
    let bin_off = (DATA_START_SECTOR + 3) * SECTOR_BYTES;
    fat32_write_entry(&mut part, bin_off, b".          ", 0x10, 5, 0);
    fat32_write_entry(&mut part, bin_off + 32, b"..         ", 0x10, 0, 0);
    let mut bin_slot: usize = 2;
    for &(name_83, bytes) in user_bins {
        if bin_slot >= 16 {
            return Err("/BIN directory exceeds 1 cluster capacity".to_string());
        }
        let c = fat32_alloc_file(&mut part, RSVD_SECTORS, FAT_SECTORS, DATA_START_SECTOR, &mut next_cluster, max_cluster, bytes)?;
        fat32_write_entry(&mut part, bin_off + bin_slot * 32, name_83, 0x20, c, bytes.len() as u32);
        bin_slot += 1;
    }

    // "/ETC" (cluster 6) & "/ETC/UI" (cluster 7).
    let etc_off = (DATA_START_SECTOR + 4) * SECTOR_BYTES;
    fat32_write_entry(&mut part, etc_off, b".          ", 0x10, 6, 0);
    fat32_write_entry(&mut part, etc_off + 32, b"..         ", 0x10, 0, 0);
    fat32_write_entry(&mut part, etc_off + 64, b"UI         ", 0x10, 7, 0);

    let ui_off = (DATA_START_SECTOR + 5) * SECTOR_BYTES;
    fat32_write_entry(&mut part, ui_off, b".          ", 0x10, 7, 0);
    fat32_write_entry(&mut part, ui_off + 32, b"..         ", 0x10, 6, 0);
    fat32_write_entry(&mut part, ui_off + 64, b"THEME   VSS", 0x20, theme_c, theme_vss.len() as u32);

    // FSInfo sector at sector 1.
    let fsinfo_off = SECTOR_BYTES;
    let free_clusters = max_cluster.saturating_sub(next_cluster);
    part[fsinfo_off..fsinfo_off + 4].copy_from_slice(&0x4161_5252u32.to_le_bytes());
    part[fsinfo_off + 484..fsinfo_off + 488].copy_from_slice(&0x6141_7272u32.to_le_bytes());
    part[fsinfo_off + 488..fsinfo_off + 492].copy_from_slice(&free_clusters.to_le_bytes());
    part[fsinfo_off + 492..fsinfo_off + 496].copy_from_slice(&next_cluster.to_le_bytes());
    part[fsinfo_off + 508..fsinfo_off + 512].copy_from_slice(&0xAA55_0000u32.to_le_bytes());

    Ok(part)
}

// ====== write_gpt_header ======

fn write_gpt_header(
    sector: &mut [u8],
    my_lba: u64,
    alternate_lba: u64,
    entry_lba: u64,
    entries_crc: u32,
) {
    sector[0..8].copy_from_slice(b"EFI PART");
    sector[8..12].copy_from_slice(&0x0001_0000u32.to_le_bytes());
    sector[12..16].copy_from_slice(&92u32.to_le_bytes());
    sector[16..20].copy_from_slice(&0u32.to_le_bytes());
    sector[20..24].copy_from_slice(&0u32.to_le_bytes());
    sector[24..32].copy_from_slice(&my_lba.to_le_bytes());
    sector[32..40].copy_from_slice(&alternate_lba.to_le_bytes());
    sector[40..48].copy_from_slice(&(PART_START_LBA as u64).to_le_bytes());
    sector[48..56].copy_from_slice(&(PART_END_LBA as u64).to_le_bytes());
    sector[56..72].copy_from_slice(&DISK_GUID);
    sector[72..80].copy_from_slice(&entry_lba.to_le_bytes());
    sector[80..84].copy_from_slice(&(GPT_ENTRY_COUNT as u32).to_le_bytes());
    sector[84..88].copy_from_slice(&(GPT_ENTRY_BYTES as u32).to_le_bytes());
    sector[88..92].copy_from_slice(&entries_crc.to_le_bytes());
    let header_crc = crc32_ieee(&sector[0..92]);
    sector[16..20].copy_from_slice(&header_crc.to_le_bytes());
}

// ====== build_usb_image_bytes ======

pub fn build_usb_image_bytes(
    loader: &[u8],
    kernel: &[u8],
    user_bins: &[(&[u8; 11], &[u8])],
) -> Result<Vec<u8>, String> {
    if loader.is_empty() || kernel.is_empty() {
        return Err("Loader and kernel images must be non-empty".to_string());
    }
    let esp = build_esp_fat32(loader, kernel, user_bins)?;
    let mut img = vec![0u8; TOTAL_SECTORS * SECTOR_BYTES];

    // LBA 0: Protective MBR (UEFI Spec 2.10 §5.2.3).
    img[446 + 4] = 0xEE;
    img[446 + 1] = 0x00;
    img[446 + 2] = 0x02;
    img[446 + 3] = 0x00;
    img[446 + 5] = 0xFF;
    img[446 + 6] = 0xFF;
    img[446 + 7] = 0xFF;
    img[446 + 8..446 + 12].copy_from_slice(&1u32.to_le_bytes());
    img[446 + 12..446 + 16].copy_from_slice(&((TOTAL_SECTORS - 1) as u32).to_le_bytes());
    img[510] = 0x55;
    img[511] = 0xAA;

    // Partition Entry Array (128 * 128 = 16384 bytes = 32 sectors).
    let mut entries = vec![0u8; GPT_ENTRY_COUNT * GPT_ENTRY_BYTES];
    entries[0..16].copy_from_slice(&ESP_TYPE_GUID);
    entries[16..32].copy_from_slice(&PART_GUID);
    entries[32..40].copy_from_slice(&(PART_START_LBA as u64).to_le_bytes());
    entries[40..48].copy_from_slice(&(PART_END_LBA as u64).to_le_bytes());
    entries[48..56].copy_from_slice(&0u64.to_le_bytes());
    for (idx, code) in "VoidOS ESP".encode_utf16().enumerate() {
        entries[56 + idx * 2..56 + idx * 2 + 2].copy_from_slice(&code.to_le_bytes());
    }
    let entries_crc = crc32_ieee(&entries);

    // Primary GPT header (LBA 1) & array (LBA 2..33).
    write_gpt_header(
        &mut img[SECTOR_BYTES..2 * SECTOR_BYTES],
        1,
        (TOTAL_SECTORS - 1) as u64,
        2,
        entries_crc,
    );
    img[2 * SECTOR_BYTES..2 * SECTOR_BYTES + entries.len()].copy_from_slice(&entries);

    // ESP FAT32 partition at LBA 2048..131038.
    let part_off = PART_START_LBA * SECTOR_BYTES;
    img[part_off..part_off + esp.len()].copy_from_slice(&esp);

    // Backup GPT array (LBA 131039..131070) & header (LBA 131071).
    let backup_array_lba = TOTAL_SECTORS - 33;
    let backup_array_off = backup_array_lba * SECTOR_BYTES;
    img[backup_array_off..backup_array_off + entries.len()].copy_from_slice(&entries);
    let backup_hdr_off = (TOTAL_SECTORS - 1) * SECTOR_BYTES;
    write_gpt_header(
        &mut img[backup_hdr_off..backup_hdr_off + SECTOR_BYTES],
        (TOTAL_SECTORS - 1) as u64,
        1,
        backup_array_lba as u64,
        entries_crc,
    );

    Ok(img)
}

// ====== write_usb_image ======

pub fn write_usb_image(image: &Path, loader: &Path, out: &Path) -> Result<usize, String> {
    let loader_bytes = fs::read(loader).map_err(|e| format!("{}: {e}", loader.display()))?;
    let kernel_bytes = fs::read(image).map_err(|e| format!("{}: {e}", image.display()))?;

    let mut owned_bins: Vec<(&[u8; 11], Vec<u8>)> = Vec::new();
    if let Some(dir) = image.parent() {
        for &(name_83, filename) in &USER_BINARIES {
            let path = dir.join(filename);
            if let Ok(bytes) = fs::read(&path) {
                owned_bins.push((name_83, bytes));
            }
        }
    }
    let refs: Vec<(&[u8; 11], &[u8])> = owned_bins.iter().map(|(n, b)| (*n, b.as_slice())).collect();
    let usb = build_usb_image_bytes(&loader_bytes, &kernel_bytes, &refs)?;
    if let Some(parent) = out.parent() {
        fs::create_dir_all(parent).map_err(|e| format!("{}: {e}", parent.display()))?;
    }
    fs::write(out, &usb).map_err(|e| format!("{}: {e}", out.display()))?;
    Ok(usb.len())
}
