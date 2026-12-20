const BITS_PER_WORD: usize = u64::BITS as usize;

#[derive(Clone, Debug, PartialEq, Eq)]
pub(super) struct BitSet {
    words: Vec<u64>,
}

impl BitSet {
    // ====== create_empty ====== //
    pub fn create_empty(bits: usize) -> Self {
        Self {
            words: vec![0; bits.div_ceil(BITS_PER_WORD)],
        }
    }

    // ====== create_full ====== //
    pub fn create_full(bits: usize) -> Self {
        Self {
            words: vec![u64::MAX; bits.div_ceil(BITS_PER_WORD)],
        }
    }

    // ====== count_words ====== //
    pub fn count_words(&self) -> usize {
        self.words.len()
    }

    // ====== contains ====== //
    pub fn contains(&self, index: usize) -> bool {
        self.words[index / BITS_PER_WORD] & (1 << (index % BITS_PER_WORD)) != 0
    }

    // ====== insert ====== //
    pub fn insert(&mut self, index: usize) {
        self.words[index / BITS_PER_WORD] |= 1 << (index % BITS_PER_WORD);
    }

    // ====== remove ====== //
    pub fn remove(&mut self, index: usize) {
        self.words[index / BITS_PER_WORD] &= !(1 << (index % BITS_PER_WORD));
    }

    // ====== intersect_with ====== //
    pub fn intersect_with(&mut self, other: &BitSet) {
        for (word, other_word) in self.words.iter_mut().zip(&other.words) {
            *word &= other_word;
        }
    }

    // ====== union_with ====== //
    pub fn union_with(&mut self, other: &BitSet) {
        for (word, other_word) in self.words.iter_mut().zip(&other.words) {
            *word |= other_word;
        }
    }

    // ====== remove_all ====== //
    pub fn remove_all(&mut self, other: &BitSet) {
        for (word, other_word) in self.words.iter_mut().zip(&other.words) {
            *word &= !other_word;
        }
    }

    // ====== copy_from ====== //
    pub fn copy_from(&mut self, other: &BitSet) {
        self.words.copy_from_slice(&other.words);
    }

    // ====== fill_zero ====== //
    pub fn fill_zero(&mut self) {
        self.words.fill(0);
    }

    // ====== fill_ones ====== //
    pub fn fill_ones(&mut self) {
        self.words.fill(u64::MAX);
    }
}
