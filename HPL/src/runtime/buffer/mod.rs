mod operations;
pub(super) use operations::execute_buffer_operation;
use std::cell::{Cell, RefCell};
use std::rc::Rc;

#[derive(Debug)]
pub(super) struct BufferStorage {
    bytes: RefCell<Vec<u8>>,
    live_bytes: Rc<Cell<usize>>,
}

#[derive(Default)]
pub(super) struct BufferBudget {
    live_bytes: Rc<Cell<usize>>,
}

impl BufferBudget {
    // ====== remaining_bytes ====== //
    pub fn remaining_bytes(&self, maximum: usize) -> usize {
        maximum.saturating_sub(self.live_bytes.get())
    }

    // ====== allocate_buffer ====== //
    pub fn allocate_buffer(&self, bytes: Vec<u8>, maximum: usize) -> Option<Rc<BufferStorage>> {
        let total = self.live_bytes.get().checked_add(bytes.len())?;
        if total > maximum {
            return None;
        }
        self.live_bytes.set(total);
        Some(Rc::new(BufferStorage {
            bytes: RefCell::new(bytes),
            live_bytes: Rc::clone(&self.live_bytes),
        }))
    }
}

impl BufferStorage {
    // ====== read_length ====== //
    pub fn read_length(&self) -> Option<usize> {
        self.bytes.try_borrow().ok().map(|bytes| bytes.len())
    }

    // ====== read_byte ====== //
    pub fn read_byte(&self, index: usize) -> Option<Option<u8>> {
        let bytes = self.bytes.try_borrow().ok()?;
        Some(bytes.get(index).copied())
    }

    // ====== write_byte ====== //
    pub fn write_byte(&self, index: usize, value: u8) -> Option<bool> {
        let mut bytes = self.bytes.try_borrow_mut().ok()?;
        let Some(slot) = bytes.get_mut(index) else {
            return Some(false);
        };
        *slot = value;
        Some(true)
    }

    // ====== copy_bytes ====== //
    pub fn copy_bytes(&self) -> Option<Vec<u8>> {
        self.bytes.try_borrow().ok().map(|bytes| bytes.clone())
    }
}

impl Drop for BufferStorage {
    // ====== drop ====== //
    fn drop(&mut self) {
        let length = self.bytes.get_mut().len();
        self.live_bytes
            .set(self.live_bytes.get().saturating_sub(length));
    }
}

impl PartialEq for BufferStorage {
    // ====== eq ====== //
    fn eq(&self, other: &Self) -> bool {
        self.bytes.try_borrow().ok().as_deref() == other.bytes.try_borrow().ok().as_deref()
    }
}

impl Eq for BufferStorage {}
