pub const PAGE: u64 = 4096;
pub const USER_BASE: u64 = 0x400000;
pub const IMAGE_LIMIT: u64 = 0x3000_0000;
pub const MAX_SEGMENTS: usize = 8;
pub const MAX_PAGES: u64 = 4096;

const HEADER_BYTES: usize = 64;
const PROGRAM_BYTES: usize = 56;
const MAX_PROGRAM_HEADERS: usize = 32;
const ET_EXEC: u16 = 2;
const ET_DYN: u16 = 3;
const PT_NULL: u32 = 0;
const PT_LOAD: u32 = 1;
const PT_DYNAMIC: u32 = 2;
const PT_NOTE: u32 = 4;
const PT_PHDR: u32 = 6;
// System V gABI Ch. 5: PT_TLS = 7.
const PT_TLS: u32 = 7;
const PT_GNU_EH_FRAME: u32 = 0x6474_e550;
const PT_GNU_STACK: u32 = 0x6474_e551;
const PT_GNU_RELRO: u32 = 0x6474_e552;
const PF_X: u32 = 1;
const PF_W: u32 = 2;
const PF_R: u32 = 4;
const DT_NULL: u64 = 0;
const DT_RELA: u64 = 7;
const DT_RELASZ: u64 = 8;
const DT_RELAENT: u64 = 9;
const DT_REL: u64 = 17;
const DT_RELSZ: u64 = 18;
const DT_JMPREL: u64 = 23;
const DT_PLTRELSZ: u64 = 2;
const RELA_ENTRY_BYTES: u64 = 24;
const R_X86_64_RELATIVE: u32 = 8;
const MAX_RELA_ENTRIES: u64 = 65536;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    TooSmall,
    Identity,
    Type,
    Machine,
    Header,
    ProgramTable,
    SegmentType,
    SegmentCount,
    Flags,
    WriteExecute,
    Alignment,
    FileRange,
    MemorySize,
    Range,
    Order,
    Entry,
    Pages,
    Relocation,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Segment {
    pub virt: u64,
    pub memory_bytes: u64,
    pub file_offset: u64,
    pub file_bytes: u64,
    pub flags: u32,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Image {
    pub entry: u64,
    pub count: usize,
    pub page_count: u64,
    pub is_pie: bool,
    pub min_virt: u64,
    pub max_virt: u64,
    pub rela_file_offset: u64,
    pub rela_count: u64,
    pub segments: [Segment; MAX_SEGMENTS],
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PagePlan {
    pub virt: u64,
    pub file_offset: u64,
    pub file_bytes: u64,
    pub writable: bool,
    pub executable: bool,
}

// ====== read_u16 ======

fn read_u16(bytes: &[u8], offset: usize) -> Option<u16> {
    let end = offset.checked_add(2)?;
    let field: [u8; 2] = bytes.get(offset..end)?.try_into().ok()?;
    Some(u16::from_le_bytes(field))
}

// ====== read_u32 ======

fn read_u32(bytes: &[u8], offset: usize) -> Option<u32> {
    let end = offset.checked_add(4)?;
    let field: [u8; 4] = bytes.get(offset..end)?.try_into().ok()?;
    Some(u32::from_le_bytes(field))
}

// ====== read_u64 ======

fn read_u64(bytes: &[u8], offset: usize) -> Option<u64> {
    let end = offset.checked_add(8)?;
    let field: [u8; 8] = bytes.get(offset..end)?.try_into().ok()?;
    Some(u64::from_le_bytes(field))
}

// ====== page_span ======

fn page_span(memory_bytes: u64) -> Option<u64> {
    Some(memory_bytes.checked_add(PAGE - 1)? / PAGE)
}

// ====== check_identity ======

fn check_identity(bytes: &[u8]) -> Result<bool, Error> {
    if bytes.len() < HEADER_BYTES {
        return Err(Error::TooSmall);
    }
    if bytes.get(..8) != Some(&[0x7f, b'E', b'L', b'F', 2, 1, 1, 0]) {
        return Err(Error::Identity);
    }
    let is_pie = match read_u16(bytes, 16) {
        Some(ET_EXEC) => false,
        Some(ET_DYN) => true,
        _ => return Err(Error::Type),
    };
    if read_u16(bytes, 18) != Some(62) {
        return Err(Error::Machine);
    }
    if read_u32(bytes, 20) != Some(1) || read_u16(bytes, 52) != Some(HEADER_BYTES as u16) {
        return Err(Error::Header);
    }
    Ok(is_pie)
}

// ====== read_segment ======

fn read_segment(bytes: &[u8], offset: usize, limit: u64, is_pie: bool) -> Result<Segment, Error> {
    let field = |position: usize| {
        read_u64(bytes, offset + position).ok_or(Error::ProgramTable)
    };
    let flags = read_u32(bytes, offset + 4).ok_or(Error::ProgramTable)?;
    let segment = Segment {
        virt: field(16)?,
        memory_bytes: field(40)?,
        file_offset: field(8)?,
        file_bytes: field(32)?,
        flags,
    };
    let alignment = field(48)?;
    if flags & !(PF_R | PF_W | PF_X) != 0 || flags & PF_R == 0 {
        return Err(Error::Flags);
    }
    if flags & PF_W != 0 && flags & PF_X != 0 {
        return Err(Error::WriteExecute);
    }
    if alignment < PAGE || !alignment.is_power_of_two() || !segment.virt.is_multiple_of(PAGE) || !segment.file_offset.is_multiple_of(PAGE) {
        return Err(Error::Alignment);
    }
    let file_end = segment.file_offset.checked_add(segment.file_bytes).ok_or(Error::FileRange)?;
    if file_end > limit {
        return Err(Error::FileRange);
    }
    if segment.memory_bytes == 0 || segment.file_bytes > segment.memory_bytes {
        return Err(Error::MemorySize);
    }
    let end = segment.virt.checked_add(segment.memory_bytes).ok_or(Error::Range)?;
    let min_allowed = if is_pie { 0 } else { USER_BASE };
    if segment.virt < min_allowed || end > IMAGE_LIMIT {
        return Err(Error::Range);
    }
    Ok(segment)
}

// ====== vaddr_to_file_offset ======

fn vaddr_to_file_offset(segments: &[Segment], vaddr: u64, size: u64) -> Option<u64> {
    let end = vaddr.checked_add(size)?;
    for seg in segments {
        let seg_file_end = seg.virt.checked_add(seg.file_bytes)?;
        if vaddr >= seg.virt && end <= seg_file_end {
            return seg.file_offset.checked_add(vaddr - seg.virt);
        }
    }
    None
}

// ====== writable_target_valid ======

fn writable_target_valid(segments: &[Segment], r_offset: u64) -> bool {
    if (r_offset & (PAGE - 1)) > PAGE - 8 {
        return false;
    }
    let Some(end) = r_offset.checked_add(8) else {
        return false;
    };
    for seg in segments {
        if seg.flags & PF_W == 0 {
            continue;
        }
        if let Some(seg_end) = seg.virt.checked_add(seg.memory_bytes) {
            if r_offset >= seg.virt && end <= seg_end {
                return true;
            }
        }
    }
    false
}

// ====== parse_dynamic_rela ======

fn parse_dynamic_rela(
    bytes: &[u8],
    dyn_off: u64,
    dyn_bytes: u64,
    segments: &[Segment],
) -> Result<(u64, u64), Error> {
    let dyn_end = dyn_off.checked_add(dyn_bytes).ok_or(Error::Relocation)?;
    if dyn_end > bytes.len() as u64 || !dyn_bytes.is_multiple_of(16) {
        return Err(Error::Relocation);
    }
    let mut rela_vaddr: Option<u64> = None;
    let mut rela_sz: u64 = 0;
    let mut rela_ent: u64 = RELA_ENTRY_BYTES;
    let count = (dyn_bytes / 16) as usize;
    for index in 0..count {
        let pos = dyn_off as usize + index * 16;
        let tag = read_u64(bytes, pos).ok_or(Error::Relocation)?;
        let val = read_u64(bytes, pos + 8).ok_or(Error::Relocation)?;
        match tag {
            DT_NULL => break,
            DT_RELA => rela_vaddr = Some(val),
            DT_RELASZ => rela_sz = val,
            DT_RELAENT => rela_ent = val,
            DT_REL | DT_RELSZ | DT_JMPREL | DT_PLTRELSZ => {
                if val != 0 {
                    return Err(Error::Relocation);
                }
            }
            _ => {}
        }
    }
    if rela_sz == 0 {
        return Ok((0, 0));
    }
    let rela_va = rela_vaddr.ok_or(Error::Relocation)?;
    if rela_ent != RELA_ENTRY_BYTES || !rela_sz.is_multiple_of(RELA_ENTRY_BYTES) {
        return Err(Error::Relocation);
    }
    let rela_count = rela_sz / RELA_ENTRY_BYTES;
    if rela_count > MAX_RELA_ENTRIES {
        return Err(Error::Relocation);
    }
    let rela_file_off = vaddr_to_file_offset(segments, rela_va, rela_sz).ok_or(Error::Relocation)?;
    let rela_file_end = rela_file_off.checked_add(rela_sz).ok_or(Error::Relocation)?;
    if rela_file_end > bytes.len() as u64 {
        return Err(Error::Relocation);
    }
    for idx in 0..(rela_count as usize) {
        let pos = rela_file_off as usize + idx * (RELA_ENTRY_BYTES as usize);
        let r_offset = read_u64(bytes, pos).ok_or(Error::Relocation)?;
        let r_info = read_u64(bytes, pos + 8).ok_or(Error::Relocation)?;
        let r_type = (r_info & 0xffff_ffff) as u32;
        if r_type != R_X86_64_RELATIVE || !writable_target_valid(segments, r_offset) {
            return Err(Error::Relocation);
        }
    }
    Ok((rela_file_off, rela_count))
}

// ====== parse ======

pub fn parse(bytes: &[u8]) -> Result<Image, Error> {
    let is_pie = check_identity(bytes)?;
    let entry = read_u64(bytes, 24).ok_or(Error::Header)?;
    let table = read_u64(bytes, 32).ok_or(Error::Header)?;
    let entry_bytes = read_u16(bytes, 54).ok_or(Error::Header)? as usize;
    let headers = read_u16(bytes, 56).ok_or(Error::Header)? as usize;
    if entry_bytes != PROGRAM_BYTES || headers == 0 || headers > MAX_PROGRAM_HEADERS {
        return Err(Error::ProgramTable);
    }
    let table_end = table.checked_add((headers * PROGRAM_BYTES) as u64).ok_or(Error::ProgramTable)?;
    if table < HEADER_BYTES as u64 || table_end > bytes.len() as u64 {
        return Err(Error::ProgramTable);
    }
    let mut image = Image {
        entry,
        count: 0,
        page_count: 0,
        is_pie,
        min_virt: u64::MAX,
        max_virt: 0,
        rela_file_offset: 0,
        rela_count: 0,
        segments: [Segment::default(); MAX_SEGMENTS],
    };
    let mut floor = 0u64;
    let mut entry_valid = false;
    let mut dynamic_ph: Option<(u64, u64)> = None;
    let mut tls_seen = false;
    for index in 0..headers {
        let offset = table as usize + index * PROGRAM_BYTES;
        let kind = read_u32(bytes, offset).ok_or(Error::ProgramTable)?;
        match kind {
            PT_NULL | PT_NOTE | PT_PHDR | PT_GNU_EH_FRAME | PT_GNU_STACK | PT_GNU_RELRO => continue,
            PT_TLS => {
                if tls_seen {
                    return Err(Error::SegmentType);
                }
                let tls_off = read_u64(bytes, offset + 8).ok_or(Error::ProgramTable)?;
                let tls_filesz = read_u64(bytes, offset + 32).ok_or(Error::ProgramTable)?;
                let tls_memsz = read_u64(bytes, offset + 40).ok_or(Error::ProgramTable)?;
                if tls_filesz > tls_memsz {
                    return Err(Error::ProgramTable);
                }
                let tls_end = tls_off.checked_add(tls_filesz).ok_or(Error::ProgramTable)?;
                if tls_end > bytes.len() as u64 {
                    return Err(Error::ProgramTable);
                }
                tls_seen = true;
                continue;
            }
            PT_DYNAMIC => {
                if !is_pie || dynamic_ph.is_some() {
                    return Err(Error::SegmentType);
                }
                let dyn_off = read_u64(bytes, offset + 8).ok_or(Error::ProgramTable)?;
                let dyn_filesz = read_u64(bytes, offset + 32).ok_or(Error::ProgramTable)?;
                dynamic_ph = Some((dyn_off, dyn_filesz));
                continue;
            }
            PT_LOAD => {}
            _ => return Err(Error::SegmentType),
        }
        if image.count == MAX_SEGMENTS {
            return Err(Error::SegmentCount);
        }
        let segment = read_segment(bytes, offset, bytes.len() as u64, is_pie)?;
        if segment.virt < floor {
            return Err(Error::Order);
        }
        let pages = page_span(segment.memory_bytes).ok_or(Error::Pages)?;
        image.page_count = image.page_count.checked_add(pages).ok_or(Error::Pages)?;
        if image.page_count > MAX_PAGES {
            return Err(Error::Pages);
        }
        if segment.virt < image.min_virt {
            image.min_virt = segment.virt;
        }
        floor = segment.virt + pages * PAGE;
        if floor > image.max_virt {
            image.max_virt = floor;
        }
        entry_valid |= segment.flags & PF_X != 0
            && entry >= segment.virt
            && entry - segment.virt < segment.file_bytes;
        *image.segments.get_mut(image.count).ok_or(Error::SegmentCount)? = segment;
        image.count += 1;
    }
    if image.count == 0 {
        return Err(Error::SegmentCount);
    }
    if !entry_valid {
        return Err(Error::Entry);
    }
    if let Some((dyn_off, dyn_filesz)) = dynamic_ph {
        let segs = image.segments.get(..image.count).unwrap_or(&[]);
        let (rela_off, rela_count) = parse_dynamic_rela(bytes, dyn_off, dyn_filesz, segs)?;
        image.rela_file_offset = rela_off;
        image.rela_count = rela_count;
    }
    Ok(image)
}

// ====== Image::pages ======

impl Image {
    pub fn pages(&self) -> impl Iterator<Item = PagePlan> + '_ {
        self.segments.get(..self.count).unwrap_or(&[]).iter().flat_map(|segment| {
            let total = segment.memory_bytes.div_ceil(PAGE);
            (0..total).map(move |index| {
                let offset = index * PAGE;
                PagePlan {
                    virt: segment.virt + offset,
                    file_offset: segment.file_offset + offset,
                    file_bytes: segment.file_bytes.saturating_sub(offset).min(PAGE),
                    writable: segment.flags & PF_W != 0,
                    executable: segment.flags & PF_X != 0,
                }
            })
        })
    }
}
