use crate::parser::{parse, Error, Image, PAGE, USER_BASE};

pub const IMAGE_END: u64 = 0x13ef000;
pub const STACK_BASE: u64 = 0x13f0000;
pub const STACK_TOP: u64 = 0x1400000;
pub const USER_END: u64 = 0x1400000;
// 3584 pages = 14 MiB image ceiling inside 8 consecutive user PTs [0x400000, 0x13ef000).
pub const MAX_IMAGE_PAGES: usize = 3584;
pub const FLAG_WRITE: u64 = 1;
pub const FLAG_EXECUTE: u64 = 2;

pub const REJECT_RANGE: u32 = 100;
pub const REJECT_PAGES: u32 = 101;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct PlanPage {
    pub virt: u64,
    pub file_offset: u64,
    pub file_bytes: u64,
    pub flags: u64,
}

#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ProcessPlan {
    pub entry: u64,
    pub count: u64,
    pub slide: u64,
    pub rela_file_offset: u64,
    pub rela_count: u64,
    pub pages: [PlanPage; MAX_IMAGE_PAGES],
}

impl Default for ProcessPlan {
    fn default() -> Self {
        Self {
            entry: 0,
            count: 0,
            slide: 0,
            rela_file_offset: 0,
            rela_count: 0,
            pages: [PlanPage { virt: 0, file_offset: 0, file_bytes: 0, flags: 0 }; MAX_IMAGE_PAGES],
        }
    }
}

// ====== error_code ======

fn error_code(error: Error) -> u32 {
    error as u32 + 1
}

// ====== compute_slide ======

fn compute_slide(image: &Image, random_seed: u64) -> Result<u64, u32> {
    if !image.is_pie {
        return Ok(0);
    }
    let span = image.max_virt.checked_sub(image.min_virt).ok_or(REJECT_RANGE)?;
    let window = IMAGE_END.checked_sub(USER_BASE).ok_or(REJECT_RANGE)?;
    if span == 0 || span > window {
        return Err(REJECT_RANGE);
    }
    let free_pages = (window - span) / PAGE;
    let slide_pages = if free_pages > 0 {
        random_seed % (free_pages + 1)
    } else {
        0
    };
    let target_base = USER_BASE.checked_add(slide_pages * PAGE).ok_or(REJECT_RANGE)?;
    target_base.checked_sub(image.min_virt).ok_or(REJECT_RANGE)
}

// ====== fill ======

fn fill(image: &Image, slide: u64, plan: &mut ProcessPlan) -> Result<(), u32> {
    plan.entry = image.entry.checked_add(slide).ok_or(REJECT_RANGE)?;
    if plan.entry < USER_BASE || plan.entry >= IMAGE_END {
        return Err(REJECT_RANGE);
    }
    plan.count = 0;
    plan.slide = slide;
    plan.rela_file_offset = image.rela_file_offset;
    plan.rela_count = image.rela_count;
    for page in image.pages() {
        let virt = page.virt.checked_add(slide).ok_or(REJECT_RANGE)?;
        if virt < USER_BASE || virt >= IMAGE_END {
            return Err(REJECT_RANGE);
        }
        let slot = plan.pages.get_mut(plan.count as usize).ok_or(REJECT_PAGES)?;
        let write = if page.writable { FLAG_WRITE } else { 0 };
        let execute = if page.executable { FLAG_EXECUTE } else { 0 };
        *slot = PlanPage {
            virt,
            file_offset: page.file_offset,
            file_bytes: page.file_bytes,
            flags: write | execute,
        };
        plan.count += 1;
    }
    Ok(())
}

// ====== build_with_limit_aslr ======

pub fn build_with_limit_aslr(
    bytes: &[u8],
    max_pages: u64,
    random_seed: u64,
    plan: &mut ProcessPlan,
) -> Result<(), u32> {
    if max_pages == 0 || max_pages > MAX_IMAGE_PAGES as u64 {
        return Err(REJECT_PAGES);
    }
    let image = parse(bytes).map_err(error_code)?;
    if image.page_count > max_pages {
        return Err(REJECT_PAGES);
    }
    let slide = compute_slide(&image, random_seed)?;
    fill(&image, slide, plan)
}

// ====== build_with_limit ======

pub fn build_with_limit(bytes: &[u8], max_pages: u64, plan: &mut ProcessPlan) -> Result<(), u32> {
    build_with_limit_aslr(bytes, max_pages, 0, plan)
}

// ====== build ======

pub fn build(bytes: &[u8], plan: &mut ProcessPlan) -> Result<(), u32> {
    build_with_limit_aslr(bytes, MAX_IMAGE_PAGES as u64, 0, plan)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::parser::PAGE;

    // ====== elf ======

    fn elf(entry: u64, flags: u32, virt: u64, memory: u64) -> Vec<u8> {
        let mut bytes = vec![0u8; 0x2000];
        bytes[..8].copy_from_slice(&[0x7f, b'E', b'L', b'F', 2, 1, 1, 0]);
        bytes[16..18].copy_from_slice(&2u16.to_le_bytes());
        bytes[18..20].copy_from_slice(&62u16.to_le_bytes());
        bytes[20..24].copy_from_slice(&1u32.to_le_bytes());
        bytes[24..32].copy_from_slice(&entry.to_le_bytes());
        bytes[32..40].copy_from_slice(&64u64.to_le_bytes());
        bytes[52..54].copy_from_slice(&64u16.to_le_bytes());
        bytes[54..56].copy_from_slice(&56u16.to_le_bytes());
        bytes[56..58].copy_from_slice(&1u16.to_le_bytes());
        bytes[64..68].copy_from_slice(&1u32.to_le_bytes());
        bytes[68..72].copy_from_slice(&flags.to_le_bytes());
        for (position, value) in [(8, 0x1000), (16, virt), (24, virt), (32, 16), (40, memory), (48, PAGE)] {
            bytes[64 + position..64 + position + 8].copy_from_slice(&value.to_le_bytes());
        }
        bytes
    }

    // ====== accepted_plan ======

    #[test]
    fn accepted_plan() {
        let mut plan = ProcessPlan::default();
        assert_eq!(build(&elf(USER_BASE, 5, USER_BASE, 2 * PAGE), &mut plan), Ok(()));
        assert_eq!((plan.entry, plan.count), (USER_BASE, 2));
        assert_eq!(plan.pages[0], PlanPage { virt: USER_BASE, file_offset: 0x1000, file_bytes: 16, flags: FLAG_EXECUTE });
        assert_eq!(plan.pages[1].file_bytes, 0);
        let last = IMAGE_END - PAGE;
        assert_eq!(build(&elf(last, 5, last, PAGE), &mut plan), Ok(()));
        let full = MAX_IMAGE_PAGES as u64 * PAGE;
        assert_eq!(build(&elf(USER_BASE, 5, USER_BASE, full), &mut plan), Ok(()));
        assert_eq!(plan.count, MAX_IMAGE_PAGES as u64);
    }

    // ====== rejected_plan ======

    #[test]
    fn rejected_plan() {
        let mut plan = ProcessPlan::default();
        assert_eq!(build(&elf(IMAGE_END, 5, IMAGE_END, PAGE), &mut plan), Err(REJECT_RANGE));
        assert_eq!(build(&elf(STACK_BASE, 5, STACK_BASE, PAGE), &mut plan), Err(REJECT_RANGE));
        let over = (MAX_IMAGE_PAGES as u64 + 1) * PAGE;
        assert_eq!(build(&elf(USER_BASE, 5, USER_BASE, over), &mut plan), Err(REJECT_PAGES));
        assert_eq!(build(&[], &mut plan), Err(Error::TooSmall as u32 + 1));
    }

    // ====== budgeted_plan ======

    #[test]
    fn budgeted_plan() {
        let mut plan = ProcessPlan::default();
        let four_pages = elf(USER_BASE, 5, USER_BASE, 4 * PAGE);
        assert_eq!(build_with_limit(&four_pages, 4, &mut plan), Ok(()));
        assert_eq!(plan.count, 4);
        assert_eq!(build_with_limit(&four_pages, 3, &mut plan), Err(REJECT_PAGES));
        assert_eq!(build_with_limit(&four_pages, 0, &mut plan), Err(REJECT_PAGES));
        assert_eq!(build_with_limit(&four_pages, MAX_IMAGE_PAGES as u64 + 1, &mut plan), Err(REJECT_PAGES));
        let sixty_four = elf(USER_BASE, 5, USER_BASE, 64 * PAGE);
        assert_eq!(build_with_limit(&sixty_four, 64, &mut plan), Ok(()));
        assert_eq!(plan.count, 64);
    }

    // ====== pie_plan_and_relocations ======

    fn pie_elf(rela_type: u32, rela_target: u64, with_jmprel: bool) -> Vec<u8> {
        let mut bytes = vec![0u8; 0x4000];
        bytes[..8].copy_from_slice(&[0x7f, b'E', b'L', b'F', 2, 1, 1, 0]);
        bytes[16..18].copy_from_slice(&3u16.to_le_bytes()); // ET_DYN
        bytes[18..20].copy_from_slice(&62u16.to_le_bytes());
        bytes[20..24].copy_from_slice(&1u32.to_le_bytes());
        bytes[24..32].copy_from_slice(&0x1000u64.to_le_bytes()); // e_entry
        bytes[32..40].copy_from_slice(&64u64.to_le_bytes()); // e_phoff
        bytes[52..54].copy_from_slice(&64u16.to_le_bytes());
        bytes[54..56].copy_from_slice(&56u16.to_le_bytes());
        bytes[56..58].copy_from_slice(&4u16.to_le_bytes()); // 4 PHs: text, rodata, data, dynamic

        let write_ph = |buf: &mut [u8], idx: usize, ptype: u32, flags: u32, off: u64, vaddr: u64, filesz: u64, memsz: u64| {
            let base = 64 + idx * 56;
            buf[base..base + 4].copy_from_slice(&ptype.to_le_bytes());
            buf[base + 4..base + 8].copy_from_slice(&flags.to_le_bytes());
            for (pos, val) in [(8, off), (16, vaddr), (24, vaddr), (32, filesz), (40, memsz), (48, PAGE)] {
                buf[base + pos..base + pos + 8].copy_from_slice(&val.to_le_bytes());
            }
        };

        write_ph(&mut bytes, 0, 1, 5, 0x1000, 0x1000, 0x100, 0x100); // text RX
        write_ph(&mut bytes, 1, 1, 4, 0x2000, 0x2000, 0x100, 0x100); // rodata R (.rela.dyn at 0x2000)
        write_ph(&mut bytes, 2, 1, 6, 0x3000, 0x3000, 0x200, 0x200); // data RW (.dynamic at 0x3000)
        write_ph(&mut bytes, 3, 2, 6, 0x3000, 0x3000, 0x80, 0x80);   // PT_DYNAMIC

        // .rela.dyn at file offset 0x2000 (1 entry = 24 bytes)
        bytes[0x2000..0x2008].copy_from_slice(&rela_target.to_le_bytes());
        bytes[0x2008..0x2010].copy_from_slice(&(rela_type as u64).to_le_bytes());
        bytes[0x2010..0x2018].copy_from_slice(&0x1040u64.to_le_bytes());

        // .dynamic at file offset 0x3000
        let dyn_entries: [(u64, u64); 5] = [
            (7, 0x2000),                           // DT_RELA
            (8, 24),                               // DT_RELASZ
            (9, 24),                               // DT_RELAENT
            (if with_jmprel { 23 } else { 0 }, 1), // optional DT_JMPREL
            (0, 0),                                // DT_NULL
        ];
        for (i, (tag, val)) in dyn_entries.iter().enumerate() {
            let off = 0x3000 + i * 16;
            bytes[off..off + 8].copy_from_slice(&tag.to_le_bytes());
            bytes[off + 8..off + 16].copy_from_slice(&val.to_le_bytes());
        }
        bytes
    }

    #[test]
    fn pie_aslr_and_relocation_validation() {
        let mut plan_a = ProcessPlan::default();
        let mut plan_b = ProcessPlan::default();
        let good = pie_elf(8, 0x3100, false);
        assert_eq!(build_with_limit_aslr(&good, 64, 17, &mut plan_a), Ok(()));
        assert_eq!(build_with_limit_aslr(&good, 64, 513, &mut plan_b), Ok(()));
        assert_ne!(plan_a.slide, plan_b.slide);
        assert_ne!(plan_a.entry, plan_b.entry);
        assert_eq!(plan_a.rela_file_offset, 0x2000);
        assert_eq!(plan_a.rela_count, 1);
        assert!(plan_a.entry >= USER_BASE && plan_a.entry < IMAGE_END);

        // Non-RELATIVE relocation must fail.
        let bad_type = pie_elf(6, 0x3100, false);
        assert_eq!(build_with_limit_aslr(&bad_type, 64, 1, &mut plan_a), Err(Error::Relocation as u32 + 1));

        // Relocation into RX text segment must fail.
        let bad_rx = pie_elf(8, 0x1008, false);
        assert_eq!(build_with_limit_aslr(&bad_rx, 64, 1, &mut plan_a), Err(Error::Relocation as u32 + 1));

        // Non-zero DT_JMPREL must fail.
        let bad_jmp = pie_elf(8, 0x3100, true);
        assert_eq!(build_with_limit_aslr(&bad_jmp, 64, 1, &mut plan_a), Err(Error::Relocation as u32 + 1));
    }
}
