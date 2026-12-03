use core::alloc::{GlobalAlloc, Layout};
use core::cell::UnsafeCell;
use core::ptr;
use core::sync::atomic::{AtomicBool, Ordering};

const MIN_ALIGN: usize = 16;
const MAGIC_FREE: u32 = 0x4652_4545;
const MAGIC_USED: u32 = 0x5553_4544;
const MAGIC_CORRUPT: u32 = 0xBAD0_DEAD;
const CANARY_TAIL: u64 = 0xD1E5_C0DE_5AFE_CA4E;
const CANARY_SIZE: usize = core::mem::size_of::<u64>();
const POISON_BYTE: u8 = 0xCC;

#[repr(C, align(16))]
struct BlockHeader {
    size: usize,
    magic: u32,
    _pad: u32,
    next: *mut BlockHeader,
}

const HEADER_SIZE: usize = core::mem::size_of::<BlockHeader>();

// ====== align_up ======

#[inline]
const fn align_up(val: usize, align: usize) -> usize {
    (val + align - 1) & !(align - 1)
}

// ====== HeapCore ======

const MAX_HEAP_REGIONS: usize = 32;

pub struct HeapCore {
    regions: [(usize, usize); MAX_HEAP_REGIONS],
    region_count: usize,
    head: *mut BlockHeader,
    initialized: bool,
    corrupted_frees: usize,
}

impl HeapCore {
    pub const fn empty() -> Self {
        Self {
            regions: [(0, 0); MAX_HEAP_REGIONS],
            region_count: 0,
            head: ptr::null_mut(),
            initialized: false,
            corrupted_frees: 0,
        }
    }

    pub fn corrupted_frees(&self) -> usize {
        self.corrupted_frees
    }

    fn contains(&self, addr: usize) -> bool {
        for i in 0..self.region_count {
            let (base, size) = self.regions[i];
            if addr >= base && addr < base.saturating_add(size) {
                return true;
            }
        }
        false
    }

    pub unsafe fn init(&mut self, base: usize, size: usize) -> bool {
        if self.initialized {
            return false;
        }
        unsafe { self.add_region(base, size) }
    }

    pub unsafe fn add_region(&mut self, base: usize, size: usize) -> bool {
        if self.region_count >= MAX_HEAP_REGIONS || base == 0 || size < HEADER_SIZE * 2 {
            return false;
        }
        let aligned = align_up(base, MIN_ALIGN);
        let lost = aligned.saturating_sub(base);
        if size <= lost + HEADER_SIZE * 2 {
            return false;
        }
        let usable = (size - lost) & !(MIN_ALIGN - 1);
        let blk = aligned as *mut BlockHeader;
        unsafe {
            (*blk).size = usable;
            (*blk).magic = MAGIC_FREE;
            (*blk)._pad = 0;
            (*blk).next = ptr::null_mut();
        }
        let mut prev: *mut BlockHeader = ptr::null_mut();
        let mut cur = self.head;
        while !cur.is_null() && (cur as usize) < (blk as usize) {
            prev = cur;
            cur = unsafe { (*cur).next };
        }
        unsafe {
            (*blk).next = cur;
        }
        if prev.is_null() {
            self.head = blk;
        } else {
            unsafe {
                (*prev).next = blk;
            }
        }
        self.regions[self.region_count] = (aligned, usable);
        self.region_count += 1;
        self.initialized = true;
        true
    }

    pub unsafe fn alloc(&mut self, layout: Layout) -> *mut u8 {
        if !self.initialized || layout.size() == 0 {
            return ptr::null_mut();
        }
        let align = layout.align().max(MIN_ALIGN);
        let req_with_canary = match layout.size().checked_add(CANARY_SIZE) {
            Some(n) => n,
            None => return ptr::null_mut(),
        };
        let req_size = align_up(req_with_canary, MIN_ALIGN);

        let mut prev: *mut BlockHeader = ptr::null_mut();
        let mut cur = self.head;

        while !cur.is_null() {
            let cur_addr = cur as usize;
            let cur_size = unsafe { (*cur).size };
            let payload_start = align_up(cur_addr + HEADER_SIZE, align);
            let total_needed = match payload_start
                .checked_sub(cur_addr)
                .and_then(|lead| lead.checked_add(req_size))
            {
                Some(n) => align_up(n, MIN_ALIGN),
                None => return ptr::null_mut(),
            };

            if cur_size >= total_needed {
                let next_free = unsafe { (*cur).next };
                let prefix_bytes = payload_start - HEADER_SIZE - cur_addr;

                // Split off an aligned prefix block if alignment padding is large enough.
                let (alloc_blk, alloc_total) = if prefix_bytes >= HEADER_SIZE + MIN_ALIGN {
                    let prefix_blk = cur;
                    let aligned_blk = (payload_start - HEADER_SIZE) as *mut BlockHeader;
                    let rem = cur_size - prefix_bytes;
                    unsafe {
                        (*prefix_blk).size = prefix_bytes;
                        (*prefix_blk).magic = MAGIC_FREE;
                        (*prefix_blk).next = aligned_blk;
                        (*aligned_blk).size = rem;
                        (*aligned_blk).magic = MAGIC_FREE;
                        (*aligned_blk).next = next_free;
                    }
                    prev = prefix_blk;
                    (aligned_blk, rem)
                } else {
                    (cur, cur_size)
                };

                let used_size = align_up(
                    (payload_start - alloc_blk as usize) + req_size,
                    MIN_ALIGN,
                );
                let tail_rem = alloc_total - used_size;
                let replacement = if tail_rem >= HEADER_SIZE + MIN_ALIGN {
                    let tail = ((alloc_blk as usize) + used_size) as *mut BlockHeader;
                    unsafe {
                        (*tail).size = tail_rem;
                        (*tail).magic = MAGIC_FREE;
                        (*tail)._pad = 0;
                        (*tail).next = next_free;
                        (*alloc_blk).size = used_size;
                    }
                    tail
                } else {
                    unsafe {
                        (*alloc_blk).size = alloc_total;
                    }
                    next_free
                };

                unsafe {
                    (*alloc_blk).magic = MAGIC_USED;
                    (*alloc_blk).next = ptr::null_mut();
                    let final_size = (*alloc_blk).size;
                    let tail_ptr = ((alloc_blk as usize) + final_size - CANARY_SIZE) as *mut u64;
                    ptr::write_volatile(tail_ptr, CANARY_TAIL ^ (alloc_blk as u64));
                }
                if prev.is_null() {
                    self.head = replacement;
                } else {
                    unsafe {
                        (*prev).next = replacement;
                    }
                }
                // Store back-offset to BlockHeader right before payload when padded.
                if payload_start != (alloc_blk as usize) + HEADER_SIZE {
                    let back_ptr = (payload_start - core::mem::size_of::<usize>()) as *mut usize;
                    unsafe {
                        *back_ptr = alloc_blk as usize;
                    }
                }
                return payload_start as *mut u8;
            }
            prev = cur;
            cur = unsafe { (*cur).next };
        }
        ptr::null_mut()
    }

    pub unsafe fn dealloc(&mut self, ptr: *mut u8, layout: Layout) {
        if !self.initialized || ptr.is_null() {
            return;
        }
        let align = layout.align().max(MIN_ALIGN);
        let addr = ptr as usize;
        let blk = if align <= MIN_ALIGN {
            (addr - HEADER_SIZE) as *mut BlockHeader
        } else {
            let candidate = (addr - HEADER_SIZE) as *mut BlockHeader;
            if self.contains(candidate as usize) && unsafe { (*candidate).magic == MAGIC_USED } {
                candidate
            } else {
                let back_ptr = (addr - core::mem::size_of::<usize>()) as *const usize;
                unsafe { (*back_ptr) as *mut BlockHeader }
            }
        };
        if !self.contains(blk as usize) {
            return;
        }
        unsafe {
            if (*blk).magic != MAGIC_USED {
                self.corrupted_frees += 1;
                return;
            }
            let blk_size = (*blk).size;
            if blk_size < HEADER_SIZE + CANARY_SIZE {
                (*blk).magic = MAGIC_CORRUPT;
                self.corrupted_frees += 1;
                return;
            }
            let tail_ptr = ((blk as usize) + blk_size - CANARY_SIZE) as *const u64;
            if ptr::read_volatile(tail_ptr) != (CANARY_TAIL ^ (blk as u64)) {
                // Quarantine corrupted block instead of returning it to the free list.
                (*blk).magic = MAGIC_CORRUPT;
                self.corrupted_frees += 1;
                return;
            }
            let payload_len = blk_size - HEADER_SIZE;
            ptr::write_bytes(((blk as usize) + HEADER_SIZE) as *mut u8, POISON_BYTE, payload_len);
            (*blk).magic = MAGIC_FREE;
        }

        // Insert into address-ordered free list and coalesce adjacent blocks.
        let mut prev: *mut BlockHeader = ptr::null_mut();
        let mut cur = self.head;
        while !cur.is_null() && (cur as usize) < (blk as usize) {
            prev = cur;
            cur = unsafe { (*cur).next };
        }
        unsafe {
            (*blk).next = cur;
        }
        if prev.is_null() {
            self.head = blk;
        } else {
            unsafe {
                (*prev).next = blk;
            }
        }

        // Coalesce with next block.
        if !cur.is_null() && (blk as usize) + unsafe { (*blk).size } == (cur as usize) {
            unsafe {
                (*blk).size += (*cur).size;
                (*blk).next = (*cur).next;
            }
        }
        // Coalesce with previous block.
        if !prev.is_null() && (prev as usize) + unsafe { (*prev).size } == (blk as usize) {
            unsafe {
                (*prev).size += (*blk).size;
                (*prev).next = (*blk).next;
            }
        }
    }

    pub fn free_bytes(&self) -> usize {
        let mut total = 0usize;
        let mut cur = self.head;
        while !cur.is_null() {
            total += unsafe { (*cur).size };
            cur = unsafe { (*cur).next };
        }
        total
    }
}

// ====== ShmAllocator (Ring 3 GlobalAlloc backed by SYS_SHM_CREATE + SYS_SHM_MAP) ======

pub struct ShmAllocator {
    pages: u64,
    lock: AtomicBool,
    core: UnsafeCell<HeapCore>,
}

unsafe impl Sync for ShmAllocator {}

impl ShmAllocator {
    pub const fn new(pages: u64) -> Self {
        Self {
            pages,
            lock: AtomicBool::new(false),
            core: UnsafeCell::new(HeapCore::empty()),
        }
    }

    fn lock(&self) {
        while self
            .lock
            .compare_exchange_weak(false, true, Ordering::Acquire, Ordering::Relaxed)
            .is_err()
        {
            core::hint::spin_loop();
        }
    }

    fn unlock(&self) {
        self.lock.store(false, Ordering::Release);
    }

    #[cfg(not(test))]
    unsafe fn grow_shm(&self, heap: &mut HeapCore, min_bytes: usize) -> bool {
        let min_pages = ((min_bytes + HEADER_SIZE * 4 + 4095) / 4096) as u64;
        let mut req_pages = if !heap.initialized {
            self.pages.max(min_pages)
        } else {
            min_pages.max(512)
        };
        let mut shm_id = crate::shm_create(req_pages);
        while shm_id <= 0 && req_pages > min_pages {
            req_pages = (req_pages.saturating_sub(256)).max(min_pages);
            shm_id = crate::shm_create(req_pages);
        }
        if shm_id <= 0 {
            return false;
        }
        let virt = crate::shm_map(shm_id as u64);
        if virt < 0x1000_0000 {
            let _ = crate::shm_unmap(shm_id as u64);
            return false;
        }
        unsafe { heap.add_region(virt as usize, (req_pages as usize) * 4096) }
    }

    #[cfg(test)]
    unsafe fn grow_shm(&self, heap: &mut HeapCore, _min_bytes: usize) -> bool {
        let _ = self.pages;
        heap.initialized
    }
}

unsafe impl GlobalAlloc for ShmAllocator {
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        self.lock();
        let heap = unsafe { &mut *self.core.get() };
        let mut ptr = if heap.initialized || unsafe { self.grow_shm(heap, layout.size()) } {
            unsafe { heap.alloc(layout) }
        } else {
            ptr::null_mut()
        };
        if ptr.is_null() && layout.size() > 0 && unsafe { self.grow_shm(heap, layout.size() + layout.align()) } {
            ptr = unsafe { heap.alloc(layout) };
        }
        self.unlock();
        ptr
    }

    unsafe fn dealloc(&self, ptr: *mut u8, layout: Layout) {
        self.lock();
        let heap = unsafe { &mut *self.core.get() };
        unsafe {
            heap.dealloc(ptr, layout);
        }
        self.unlock();
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn alloc_dealloc_alignment_and_coalescing() {
        let mut backing = vec![0u8; 64 * 1024];
        let mut heap = HeapCore::empty();
        assert!(unsafe { heap.init(backing.as_mut_ptr() as usize, backing.len()) });
        let initial_free = heap.free_bytes();

        let l1 = Layout::from_size_align(64, 16).unwrap();
        let l2 = Layout::from_size_align(512, 64).unwrap();
        let l3 = Layout::from_size_align(4096, 4096).unwrap();

        let p1 = unsafe { heap.alloc(l1) };
        let p2 = unsafe { heap.alloc(l2) };
        let p3 = unsafe { heap.alloc(l3) };
        assert!(!p1.is_null() && (p1 as usize) % 16 == 0);
        assert!(!p2.is_null() && (p2 as usize) % 64 == 0);
        assert!(!p3.is_null() && (p3 as usize) % 4096 == 0);

        // OOM returns null cleanly.
        let huge = Layout::from_size_align(128 * 1024, 16).unwrap();
        assert!(unsafe { heap.alloc(huge) }.is_null());

        // Dealloc in non-FIFO order and verify full coalescing.
        unsafe {
            heap.dealloc(p2, l2);
            heap.dealloc(p1, l1);
            heap.dealloc(p3, l3);
        }
        assert_eq!(heap.free_bytes(), initial_free);

        // Add a second independent backing region and verify large allocation + reclaim.
        let mut backing2 = vec![0u8; 128 * 1024];
        assert!(unsafe { heap.add_region(backing2.as_mut_ptr() as usize, backing2.len()) });
        let big = Layout::from_size_align(96 * 1024, 64).unwrap();
        let p4 = unsafe { heap.alloc(big) };
        assert!(!p4.is_null() && (p4 as usize) % 64 == 0);
        unsafe {
            heap.dealloc(p4, big);
        }
        assert!(heap.free_bytes() > initial_free + 100 * 1024);
        assert_eq!(heap.corrupted_frees(), 0);
    }

    #[test]
    fn poison_and_tail_canary_quarantine() {
        let mut backing = vec![0u8; 64 * 1024];
        let mut heap = HeapCore::empty();
        assert!(unsafe { heap.init(backing.as_mut_ptr() as usize, backing.len()) });

        let layout = Layout::from_size_align(48, 16).unwrap();
        let p = unsafe { heap.alloc(layout) };
        assert!(!p.is_null());
        unsafe {
            ptr::write_bytes(p, 0x42, 48);
            heap.dealloc(p, layout);
            // Payload must be poisoned with 0xCC after dealloc.
            for i in 0..48 {
                assert_eq!(ptr::read_volatile(p.add(i)), POISON_BYTE);
            }
            // Double free must be rejected and counted.
            heap.dealloc(p, layout);
        }
        assert_eq!(heap.corrupted_frees(), 1);

        // Corrupt the tail canary -> block must be quarantined and not returned to free list.
        let p2 = unsafe { heap.alloc(layout) };
        assert!(!p2.is_null());
        let free_before = heap.free_bytes();
        unsafe {
            // Tail canary lives at the end of the rounded block (48 + 8 = 56 -> aligned to 64; tail at +56..+64).
            ptr::write_volatile(p2.add(56), 0xFF);
            heap.dealloc(p2, layout);
        }
        assert_eq!(heap.corrupted_frees(), 2);
        assert_eq!(heap.free_bytes(), free_before);
    }
}
