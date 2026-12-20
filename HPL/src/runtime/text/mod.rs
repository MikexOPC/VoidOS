use std::cell::Cell;
use std::rc::Rc;

#[derive(Debug)]
pub(super) struct TextStorage {
    pub text: String,
    live_bytes: Rc<Cell<usize>>,
}

#[derive(Default)]
pub(super) struct TextBudget {
    live_bytes: Rc<Cell<usize>>,
}

impl TextBudget {
    // ====== remaining_bytes ====== //
    pub fn remaining_bytes(&self, maximum: usize) -> usize {
        maximum.saturating_sub(self.live_bytes.get())
    }

    // ====== store_text ====== //
    pub fn store_text(&self, text: String, maximum: usize) -> Option<Rc<TextStorage>> {
        let total = self.live_bytes.get().checked_add(text.len())?;
        if total > maximum {
            return None;
        }
        self.live_bytes.set(total);
        Some(Rc::new(TextStorage {
            text,
            live_bytes: Rc::clone(&self.live_bytes),
        }))
    }
}

impl Drop for TextStorage {
    // ====== drop ====== //
    fn drop(&mut self) {
        self.live_bytes
            .set(self.live_bytes.get().saturating_sub(self.text.len()));
    }
}

impl PartialEq for TextStorage {
    // ====== eq ====== //
    fn eq(&self, other: &Self) -> bool {
        self.text == other.text
    }
}

impl Eq for TextStorage {}
